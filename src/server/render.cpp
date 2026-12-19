#include "server/render.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <memory>
#include <vector>

#include "config/render_config.hpp"
#include "config/sim_data.hpp"
#include "core/annotation_font.hpp"
#include "core/annotation_overlay.hpp"
#include "core/color_util.hpp"
#include "core/def.hpp"
#include "core/ev_anchor.hpp"
#include "core/lens_proj_build.hpp"
#include "core/math.hpp"
#include "core/parallel_rows.hpp"  // row-parallel dispatch for the fused pixel loop in PostSnapshot()
#include "core/raypath.hpp"
#include "core/scatter_accum.hpp"  // MakeCameraRotation (single source of the camera rotation chain)
#include "core/shared/projection_shared.h"
#include "util/channel_math.hpp"
#include "util/color_data.hpp"
#include "util/color_space.hpp"
#include "util/ink_transfer.hpp"
#include "util/label_viewport_clamp.hpp"


namespace lumice {

// Color transforms (SpectrumToXyz, kNormScale) live in core/color_util.hpp.
// Projection is single-sourced by lm_proj::ProjectExitToPixel (see
// core/shared/projection_shared.h); the host builds its ProjParams via
// BuildProjParams (see core/lens_proj_build.hpp). The old per-type
// GetProjFunc + inline overlap_fwd lambda + Pass 2 hand-rewrite are gone —
// one per-ray call now returns 0/1/2 pixel hits with bump_landed to split
// main from overlap.


namespace {

// The half of an annotation::Request that is the same for every mask this consumer builds: the
// view geometry, straight off the config, and masks-only. The caller adds the one angle list (and,
// for angular_dist, the reference direction; view_dist needs none — core derives its centre, the
// optical axis, from the view fields written here) that distinguishes its family. Single-sourced because
// a view field written into one family's request and forgotten in another's would put that
// family's lines on a different projection than the image they are drawn onto.
annotation::Request MakeMaskRequest(const RenderConfig& config) {
  annotation::Request req;
  req.view.width = config.resolution_[0];
  req.view.height = config.resolution_[1];
  req.view.lens_type = config.lens_.type_;
  req.view.fov_deg = config.lens_.fov_;
  req.view.lens_shift[0] = config.lens_shift_[0];
  req.view.lens_shift[1] = config.lens_shift_[1];
  req.view.overlap = config.overlap_;
  req.view.az_deg = config.view_.az_;
  req.view.el_deg = config.view_.el_;
  req.view.roll_deg = config.view_.ro_;
  req.view.visible = config.visible_;
  // The second clip dimension, ANDed with `visible`. It has to be forwarded here and not left at
  // false: BuildVisibleMask clips the background sky by front_, so an annotation that ignored it
  // would draw its line or marker over the half that was clipped away.
  req.view.front = config.front_;
  // The globe's far side: its curves ride along in every family's call (Overlay::far_side) and
  // are composited under the near ones. Inert off the globe and at 0.
  req.view.globe_back_fade = config.globe_back_fade_;
  // Masks only BY DEFAULT. Whether a given call also wants the label anchors is a per-FAMILY
  // question — each family has its own *_label_ switch — so it is left to the caller, exactly as
  // the angle list is, and for the same reason: a request field that varies per family cannot have
  // a correct value here. The curve walk is several times cheaper than the mask sweep, but it is
  // not free, and a family whose labels are switched off must not pay for it.
  req.labels = false;
  return req;
}

// Move one ComputeOverlay call's label anchors into a per-family list, stamping each with the
// index of the config line it annotates.
//
// The rewrite is the point. Core sets Label::index to the position within the REQUEST's angle
// list, and every request built here carries exactly one angle, so what comes back is always 0.
// Merging several such answers into one list without restamping would leave every label claiming
// to belong to the family's first line — and the compositor reads that index to find the colour
// and the opacity to paint it in.
void AppendLabels(const std::vector<annotation::Label>& in, int line_index, std::vector<annotation::Label>& out) {
  out.reserve(out.size() + in.size());
  for (const annotation::Label& label : in) {
    annotation::Label copy = label;
    copy.index = line_index;
    out.push_back(std::move(copy));
  }
}

// The horizon annotation's appearance. Fixed constants, not config: core has no per-annotation
// appearance fields for it (unlike GridLineParam), and inventing config for one line is a wider
// decision than drawing it. The value is the GUI overlay's own horizon default, sRGB {0.8, 0.2,
// 0.2} at alpha 0.6 (gui_state.hpp horizon_color / horizon_alpha).
//
// File scope rather than local to PostSnapshot because the horizon's LINE and its LABELS have to
// be the same colour, and they are painted by two different functions. Two copies of 0.6f would be
// two things free to drift apart.
constexpr float kOutlineAlpha = 0.6f;
constexpr float kOutlineSrgb[3]{ 0.8f, 0.2f, 0.2f };

// One annotation layer composited over what is already there, in LINEAR RGB. Both renderer-side
// callers of this rule live in this file (PostSnapshot's four layer blends and PaintLabels' text),
// which is why it is here rather than in util/.
//
// screen is the additive path's usual `mix`, unchanged. print does NOT read line_rgb at all: under
// kPrint the annotation is ink like everything else, and ink has only one degree of freedom —
// how much of it there is (doc/rendering/print-mode-subtractive-ink.md §5, "one rule, four instances"). This
// is what makes the print annotations visible on white paper BY CONSTRUCTION rather than by
// choosing a colour that happens to contrast: multiplying by (1 - alpha) can only darken.
//
// Why (1 - alpha) and not a second density constant of its own: the density law
// out = out * 10^(-D_line * alpha) is satisfied exactly by taking D_line * alpha := -log10(1 -
// alpha), which collapses to this multiply. So the existing alpha — already the user's "how opaque
// is this line" knob — IS the ink coverage, and print needs no per-mode palette and no new
// calibrated constant beside the kInkGamma of the main image.
//
// Its GLSL counterpart is blendAnnotationColor() in src/gui/preview_renderer.cpp. The two are
// structurally the same (one tone branch, same algebra) but NOT signature-compatible: the shader
// keeps its own two independent multipliers (edge falloff `t` times layer alpha) where this side
// has a single alpha already folded by the caller.
inline float BlendAnnotation(float base, float alpha, float line_rgb, bool print_mode) {
  return print_mode ? base * (1.0f - alpha) : base * (1.0f - alpha) + line_rgb * alpha;
}

// The "no energy at all" colour, in LINEAR RGB — the one value both frame paths agree an unexposed
// pixel has. screen's is black, which is what the std::memset this replaced meant literally.
// print's is the paper: an unexposed sheet. It is also, by construction, what PostSnapshot's pixel
// loop computes for a pixel with no energy and no sky term (0 + nothing, or paper * 10^(-0)), so a
// frame built on it composites the annotations onto the same base the exposed path would have.
// Writing it as one function with the tone as an argument keeps AC5 ("a masked or unexposed region
// is that mode's zero-energy colour") as a single rule instead of a special case bolted onto one
// mode.
void ZeroEnergyLinearRgb(bool print_mode, const float paper[3], float out[3]) {
  for (int j = 0; j < 3; j++) {
    out[j] = print_mode ? std::clamp(paper[j], 0.0f, 1.0f) : 0.0f;
  }
}

// The channel-B-R display mode applied to ONE pixel's linear RGB, in place: the post-process that
// turns what the Normal mode would show into its grey B - R diagnostic (util/channel_math.hpp owns
// the formula). The formula reads POST-GAMMA values, while every stage after this one — the
// annotation blend, the clamp, the one final gamma — works in linear, so the result is carried back
// to linear with SrgbToLinear, the exact inverse of LinearToSrgb, and the rest of the chain runs
// unchanged. That is what keeps the annotations drawn ON the diagnostic image with their own
// colours, as they are drawn on the normal one.
//
// The clamp before the gamma is the display chain's own clamp, moved earlier: B_srgb and R_srgb are
// the channels of the DISPLAYED pixel, so they are taken after the same [0, 1] clamp the final
// write applies.
//
// No-op outside kDisplayChannelBr, and under kPrint: print never computes R and B separately (it
// reads the scalar Y alone), so there is no B - R to show and the field is kept but inert — the
// server warns about that combination at commit (WarnChannelMathIgnoredFields in server.cpp).
//
// The ONE implementation of this step for every frame path — the fused loop, the zero-scale exit
// and the no-frame fill — so the three cannot drift: an unexposed pixel is R == B == 0, which the
// formula maps to mid grey on every path alike.
void ApplyDisplayMode(RenderConfig::DisplayMode mode, bool print_mode, float rgb[3]) {
  if (mode != RenderConfig::kDisplayChannelBr || print_mode) {
    return;
  }
  const float r_srgb = LinearToSrgb(std::clamp(rgb[0], 0.0f, 1.0f));
  const float b_srgb = LinearToSrgb(std::clamp(rgb[2], 0.0f, 1.0f));
  const float gray = SrgbToLinear(ChannelMathBrGray(r_srgb, b_srgb));
  for (int j = 0; j < 3; j++) {
    rgb[j] = gray;
  }
}

// The "no energy at all" image, for the early exit that has no frame to draw on at all (no ray has
// landed yet, or a degenerate resolution). The other exit — a live frame with a zero exposure
// scale — no longer comes here: it draws the annotations onto this same colour instead, in
// PostSnapshot.
void FillZeroEnergyImage(uint8_t* buf, size_t total_pix, bool print_mode, const float paper[3],
                         RenderConfig::DisplayMode display_mode) {
  float zero_energy[3];
  ZeroEnergyLinearRgb(print_mode, paper, zero_energy);
  ApplyDisplayMode(display_mode, print_mode, zero_energy);
  uint8_t srgb[3];
  for (int j = 0; j < 3; j++) {
    srgb[j] = static_cast<uint8_t>(LinearToSrgb(zero_energy[j]) * 255);
  }
  for (size_t i = 0; i < total_pix; i++) {
    for (int j = 0; j < 3; j++) {
      buf[i * 3 + j] = srgb[j];
    }
  }
}

}  // namespace

// =============== Renderer ===============
RenderConsumer::RenderConsumer(RenderConfig config, int thread_budget, ColorClassTable class_table, SunParam sun,
                               size_t renderer_index)
    : config_(std::move(config)), thread_budget_(thread_budget),
      short_pix_(static_cast<float>(std::min(config_.resolution_[0], config_.resolution_[1]))), sun_(sun),
      renderer_index_(renderer_index),
      internal_xyz_(std::make_unique<double[]>(config_.resolution_[0] * config_.resolution_[1] * 3)),
      class_table_(std::move(class_table)),
      lane_pixel_count_(static_cast<size_t>(config_.resolution_[0]) * static_cast<size_t>(config_.resolution_[1])) {
  // Borrow the first pair up front so the two snapshot getters never see a null
  // buffer before the first PrepareSnapshot/PostSnapshot — the pool zero-fills fresh
  // allocations, matching what the make_unique members these replaced guaranteed.
  const size_t buf_elems = lane_pixel_count_ * 3u;
  snapshot_xyz_ = xyz_pool_->Acquire(buf_elems);
  snapshot_image_buffer_ = image_pool_->Acquire(buf_elems);

  // The camera rotation is core's, not this file's: MakeCameraRotation (core/scatter_accum.hpp)
  // held an exact copy of the chain that used to be spelled out here, and the annotation overlay
  // needs the same one. Three call sites, one derivation.
  rot_ = MakeCameraRotation(config_);

  // Once per consumer, right after rot_ is final — see the member's declaration for why a
  // single build covers the whole lifetime.
  visible_mask_ = BuildVisibleMask(config_, rot_, short_pix_, thread_budget_);
  far_visible_mask_ = BuildFarVisibleMask(config_, rot_, short_pix_, thread_budget_);
  if (NeedsFarXyzShadow(config_)) {
    // value-initialised (zeroed), as internal_xyz_ is
    internal_far_xyz_ = std::make_unique<double[]>(buf_elems);
    snapshot_near_xyz_ = std::make_unique<float[]>(buf_elems);
    snapshot_far_xyz_ = std::make_unique<float[]>(buf_elems);
  }
  RebuildAngularDistMasks();
  RebuildViewDistMasks();
  RebuildGridMasks();
  // Where every named reference direction lands, whether or not the config asks to draw it. Not
  // gated on which markers are enabled, and deliberately so — that is an appearance question, so a
  // config that turns one on mid-run arrives through ResetWith with no rebuild, and a table
  // computed only for the flags held here would be missing exactly the entry the user has just
  // asked for. Same argument the horizon mask's declaration makes, and the cost is far smaller:
  // this request carries no angle list and no labels, so ComputeOverlay does the drawable sweep
  // and six forward projections, not a level-set sweep per line.
  RebuildMarkerPoints();
  // Same lifetime argument as the three mask families: the label half depends on an appearance
  // flag that ResetWith can change, so it is (re)built here AND there rather than once. The mask
  // half rides along on the same call, which is what leaves the horizon with ONE computation.
  RebuildHorizonAnnotation();

  // task-339.3: allocate one W*H Y-lane per color class (compact by z-order).
  // Empty class table → no lane state, pre-336 zero heap allocations.
  if (HasColorClasses() && lane_pixel_count_ > 0) {
    size_t class_count = class_table_.LaneCount();
    if (class_table_.program_.enabled) {
      conflicts_.resize(class_table_.classes_.size());
      lane_pool_ = std::make_shared<FrameBufferPool<float>>();
    }
    lane_y_.resize(class_count);
    snapshot_lane_y_.resize(class_count);
    for (size_t i = 0; i < class_count; ++i) {
      lane_y_[i] = std::make_unique<double[]>(lane_pixel_count_);
      snapshot_lane_y_[i] = lane_pool_ ? lane_pool_->Acquire(lane_pixel_count_) :
                                         std::shared_ptr<float[]>(std::make_unique<float[]>(lane_pixel_count_));
    }
  }
}

const float* RenderConsumer::GetColorClassLaneY(size_t class_idx) const {
  if (class_idx >= snapshot_lane_y_.size()) {
    return nullptr;
  }
  return snapshot_lane_y_[class_idx].get();
}

bool RenderConsumer::HasColorClassSignal(size_t class_idx) const {
  if (class_idx >= snapshot_lane_y_.size()) {
    return false;
  }
  const float* lane = snapshot_lane_y_[class_idx].get();
  if (lane == nullptr) {
    return false;
  }
  for (size_t i = 0; i < lane_pixel_count_; i++) {
    if (lane[i] > 0.0f) {
      return true;
    }
  }
  return false;
}

float RenderConsumer::AxisSolidAngle() const {
  // Rebuilt rather than cached: it is a handful of trig, called once per snapshot, and taking it
  // from the same BuildProjParams the per-ray path uses is what stops it being computed against a
  // fov, a resolution or an overlap the projection did not actually use.
  return ComputeAxisSolidAngle(BuildProjParams(config_, rot_, short_pix_));
}

// task-336.3: single source of truth for the mono-image exposure scale (see
// plan §1.1). PostSnapshot() below calls this so the inline scale and the
// compositor's scale can never drift apart.
float RenderConsumer::ExposureScale() const {
  int total_pix = config_.resolution_[0] * config_.resolution_[1];
  if (total_pix <= 0) {
    return 0.0f;
  }
  if (config_.ev_mode_ == RenderConfig::kAbsolute) {
    if (snapshot_emitted_energy_ <= 0.0) {
      return 0.0f;
    }
    return static_cast<float>(config_.intensity_factor_ * kNormScale * total_pix / snapshot_emitted_energy_);
  }

  // kRelative: anchor to the SCENE's sky radiance, which is the same number the GUI anchors to.
  //
  // The denominator is `Omega_axis(this view) * L99_sky`, and the two factors answer two
  // different questions that used to be answered by one P99 over this renderer's own buffer:
  //   * L99_sky (anchor_l99_sky_) is HOW BRIGHT THE SKY IS — a P99 radiance per steradian over
  //     the session's fixed full-sky equal-area anchor plane, invariant to lens, fov, view,
  //     `visible` and output resolution. Measured once per snapshot by AnchorConsumer and pushed
  //     in by DoSnapshot; see core/anchor_buffer.hpp for why it is a radiance and not a raw P99.
  //   * Omega_axis converts that radiance into the units THIS buffer holds. Each pixel here
  //     accumulated the energy arriving over its own solid angle, so the buffer is `L * Omega_p`;
  //     dividing by the ON-AXIS solid angle leaves `L * m(pos) / L99_sky`, where
  //     m = Omega_p / Omega_axis is exactly the relative illumination the GUI preview shader
  //     applies per pixel (src/gui/preview_jacobian.hpp). That is why the two sides now agree
  //     even though the expressions do not look alike: the GUI's texture holds bare L and its
  //     shader carries m(pos), so its scalar needs no Omega_axis, and the two chains meet on the
  //     same per-pixel product.
  //
  // The GUI reaches its half in two hops -- ComputeEvAuto returns
  // ev = log2(target_linear * snapshot_intensity / anchor), the pipeline consumes it as
  // intensity_factor = 2^ev, and the shader then multiplies raw Y by
  // intensity_scale = intensity_factor / snapshot_intensity. The snapshot_intensity CANCELS
  // between those two hops, leaving an effective per-pixel multiplier of target_linear / anchor.
  // That is why the expression below carries no energy term at all, neither emitted nor landed:
  // an anchor that is itself a statistic over the accumulation cannot contain one. (Same
  // cancellation, same reason, as ParticipatingExposureScale below -- see its comment for the
  // failure mode a naive mirror of ComputeEvAuto's numerator produces.)
  //
  // What is deliberately NOT reproduced is ComputeEvAuto's clamp to [-6, 6] stops. That clamp
  // guards a GUI slider's usable range; applying it here would make the CLI's brightness depend
  // on a UI affordance the CLI does not have.
  if (anchor_l99_sky_ <= 0.0f) {
    return 0.0f;
  }
  const float omega_axis = AxisSolidAngle();
  if (omega_axis <= 0.0f) {
    return 0.0f;
  }
  const float target_linear = TargetWhiteToLinear(kAnchorTargetWhite);
  if (target_linear <= 0.0f) {
    return 0.0f;
  }
  return config_.intensity_factor_ * target_linear / (omega_axis * anchor_l99_sky_);
}

// task-347 (Fix B): composite-path self-anchored exposure scale. See
// declaration comment in render.hpp for the full contract.
//
// Formula derivation: `ComputeEvAuto` returns EV = log2(target_linear ·
// snapshot_intensity / p99_raw_y), and the mono pipeline consumes it as
// `intensity_factor = 2^ev`, then the shader multiplies raw pixel Y by
// `intensity_scale = intensity_factor / snapshot_intensity`. So the effective
// per-pixel multiplier the mono pipeline applies to the raw Y-lane at anchor
// is `target_linear / p99_raw_y` — the snapshot_intensity factor CANCELS.
// The composite pipeline applies our returned `s` directly to lane[p], so `s`
// must reproduce that same effective multiplier without the intermediate
// `pow(2, log2(...))` round-trip. Hence the formula below — no
// snapshot_intensity in the numerator (a naive mirror of ComputeEvAuto's
// numerator would give `s = target_linear · snapshot_intensity / p99`,
// blowing up bytes by snapshot_intensity, which is 10^7 on a 400k-ray fixture).
float RenderConsumer::ParticipatingExposureScale(float participating_p99_y) const {
  if (participating_p99_y <= 0.0f || snapshot_intensity_ <= 0.0f) {
    return 0.0f;
  }
  // target_white on the 0-255 sRGB scale, converted to linear by
  // `core/ev_anchor.hpp::TargetWhiteToLinear` — the same reverse transform
  // ComputeEvAuto uses, now with a single owner rather than a mirrored copy.
  // The 135 itself is `kAnchorTargetWhite`, shared with the kRelative branch of ExposureScale().
  const float target_linear = TargetWhiteToLinear(kAnchorTargetWhite);
  if (target_linear <= 0.0f) {
    return 0.0f;
  }
  return config_.intensity_factor_ * target_linear / participating_p99_y;
}

float RenderConsumer::CompositeAnchorScale(float participating_p99_y) const {
  if (config_.ev_mode_ == RenderConfig::kAbsolute) {
    return ExposureScale();
  }
  return ParticipatingExposureScale(participating_p99_y);
}


void RenderConsumer::ConsumeDeviceFused(const SimData& data) {
  // S1 device-fused: backend already accumulated XYZ on-device; skip
  // projection and fold the pixel buffer into internal_xyz_.
  // The batch carries ONE plane PER RENDERER (SessionSpec::renders order); this consumer's
  // is the one at renderer_index_, the position the server built it at. Release-safe shape
  // gate rather than an assert: a renderer-order disagreement between server and backend
  // would otherwise fold another renderer's plane (or read past the vector) in a -DNDEBUG
  // build with nothing but a wrong picture to show for it.
  auto t0 = std::chrono::steady_clock::now();
  // Charged up front, as the host path does: the emitted energy is a property of the batch,
  // not of whether this consumer can find its plane in it.
  total_emitted_energy_ += data.emitted_energy_;
  const size_t total = static_cast<size_t>(config_.resolution_[0]) * static_cast<size_t>(config_.resolution_[1]) * 3u;
  const bool plane_ok = renderer_index_ < data.xyz_pixel_data_.size() &&
                        data.xyz_pixel_data_[renderer_index_].size() == total &&
                        renderer_index_ < data.xyz_landed_weight_.size();
  if (!plane_ok) {
    if (!logged_plane_mismatch_) {
      ILOG_ERROR(logger_,
                 "RenderConsumer: device-fused batch carries {} plane(s) but this consumer is renderer {} "
                 "expecting {} floats (got {}) — server/backend renderer order disagree; dropping the batch's "
                 "pixels for this renderer",
                 data.xyz_pixel_data_.size(), renderer_index_, total,
                 renderer_index_ < data.xyz_pixel_data_.size() ? data.xyz_pixel_data_[renderer_index_].size() : 0u);
      logged_plane_mismatch_ = true;
    }
    consume_count_++;
    return;
  }
  // The plane is one drain window's worth of fp32 atomics, bounded by the window; the
  // chain that grows with the run is this fold, and it lands in a double.
  const std::vector<float>& plane = data.xyz_pixel_data_[renderer_index_];
  for (size_t i = 0u; i < total; ++i) {
    internal_xyz_[i] += plane[i];
  }
  // The far side's share, as its own plane. A backend that does not deliver it leaves the share at
  // zero, which PostSnapshot reads as "all of this pixel's light is near-side" — the behaviour
  // before the far side had its own clip, never worse than that.
  if (internal_far_xyz_ != nullptr && renderer_index_ < data.xyz_pixel_data_far_.size() &&
      data.xyz_pixel_data_far_[renderer_index_].size() == total) {
    const std::vector<float>& far_plane = data.xyz_pixel_data_far_[renderer_index_];
    for (size_t i = 0u; i < total; ++i) {
      internal_far_xyz_[i] += far_plane[i];
    }
  }
  total_intensity_ += data.xyz_landed_weight_[renderer_index_];
  // task-358.1 Step 4 (AC3): fold the device per-color-class Y-lane accumulator
  // into lane_y_. Layout (matches Metal MSL write side):
  //     lane_pixel_data_[c * (W*H) + (py*W+px)]
  // Same double fold as the XYZ plane above, and the same accumulator type CPU
  // AccumulateColorClassLanes adds into — the two are numerically comparable for
  // the AC3 visual parity target. Note: on-device order of atomic_fetch_add per
  // pixel is non-deterministic, so Y values are numerically-close-not-bitwise-
  // identical to CPU — this affects AC3 visual (which is exact-parity-not-required)
  // but NOT AC1 mask parity (mask bits are OR-accumulated → order-independent).
  const size_t pix_wh = static_cast<size_t>(config_.resolution_[0]) * static_cast<size_t>(config_.resolution_[1]);
  const size_t lane_slots = lane_y_.size();
  // Shape check gates the accumulation loop itself (not just an assert) —
  // release builds compile out assert (-DNDEBUG), so a backend/consumer
  // resolution or class_count disagreement must fall through to the warn
  // branch below instead of indexing lane_pixel_data_ with a stride that
  // doesn't match its actual size (code-review-01 Major: this used to be an
  // assert-only guard, i.e. a heap-buffer-overflow read in release).
  // Same per-renderer slicing as the XYZ plane above: lane_pixel_data_[renderer_index_].
  static const std::vector<float> kNoLanes;
  const std::vector<float>& lanes =
      renderer_index_ < data.lane_pixel_data_.size() ? data.lane_pixel_data_[renderer_index_] : kNoLanes;
  const bool lane_shape_ok = !lanes.empty() && lane_slots > 0 && data.lane_class_count_ > 0 && pix_wh > 0 &&
                             lanes.size() == data.lane_class_count_ * pix_wh + class_table_.TieSlots();
  if (lane_shape_ok) {
    // Iterate min(server-side lane count, drained class count) — the server
    // sizes lane_y_ from RaypathColorConfig at consumer construction so both
    // paths should agree, but tolerate a smaller drain gracefully rather than
    // walking past the smaller allocation.
    const size_t n_classes = std::min(lane_slots, data.lane_class_count_);
    for (size_t i = 0; i < class_table_.TieSlots(); ++i) {
      if (lanes[data.lane_class_count_ * pix_wh + i] > 0)
        conflicts_[i / conflicts_.size()] |= 1u << (i % conflicts_.size());
    }
    for (size_t c = 0; c < n_classes; ++c) {
      double* dst = lane_y_[c].get();
      const float* src = lanes.data() + c * pix_wh;
      for (size_t p = 0; p < pix_wh; ++p) {
        dst[p] += src[p];
      }
    }
  } else if (HasColorClasses() && !logged_missing_component_) {
    // Backend has raypath_color but delivered no usable lane data — either
    // no lane data at all (backend not extended for device-side lanes yet),
    // or a class_count/resolution mismatch that would have produced a
    // shape-mismatched drain. Log once so a config author sees the
    // regression rather than silently empty/skipped lanes.
    ILOG_WARN(logger_,
              "RenderConsumer: raypath_color configured but this device-fused batch delivered no usable "
              "per-class Y-lane data (lane_pixel_data_ empty or shape mismatch: size={} expected={}). Backend "
              "may not be extended for device-side lane accumulation yet, or class_count/resolution disagree "
              "between backend and consumer.",
              lanes.size(), data.lane_class_count_ * pix_wh);
    logged_missing_component_ = true;
  }
  // Count toward the consume profile (proj=0: device did the projection).
  // The batch-invariance positive control reads "Consume profile: N batches"
  // to confirm the commit grain took effect — the device-fused branch must
  // bump the counter or that witness reads 0 / the line never logs.
  consume_count_++;
  consume_accum_us_ += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
}


// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void RenderConsumer::Consume(const SimData& data) {
  // The OUTER per-renderer container being non-empty is the "device-fused batch" signal —
  // a property of the batch, not of which renderer this consumer is, hence no index here.
  if (!data.xyz_pixel_data_.empty()) {
    ConsumeDeviceFused(data);
    return;
  }

  // scrum-258.1: SimData carries a single payload form — outgoing_d_/w_
  // (plus the optional per-ray outgoing_wl_ added in scrum-268.8 (DR-3)) —
  // regardless of whether the simulator ran via the legacy CPU path or a
  // TraceBackend (exit seam). Both converge here and run through the
  // projection pipeline below.
  // Charged up front, before any early-out or ray-dependent branch below: the
  // emitted energy of a batch is a property of the batch, not of how many of its
  // rays survived. A batch whose rays are all filtered away still emitted them,
  // and under an absolute scale it must still enlarge the denominator — that is
  // precisely how a heavily filtered scene ends up correctly darker instead of
  // being re-brightened back to the unfiltered look.
  total_emitted_energy_ += data.emitted_energy_;

  // Legacy-CPU worker-side projection: the worker already ran every outgoing ray of this
  // batch through ProjectAndClassifyRay for each renderer (Simulator::SimulateOneWavelength)
  // and the batch carries the result in SimData::projected_, one entry per renderer in
  // SessionSpec::renders order. Skip the projection loop below and accumulate straight from
  // this consumer's entry. The OUTER vector being non-empty is the "worker-projected batch"
  // signal, the same convention xyz_pixel_data_ uses above; it is empty on every batch the
  // worker did not project (GPU exit-seam, device-fused — already returned above — and any
  // legacy-CPU batch that carried no renderer).
  //
  // Release-safe shape gate rather than an assert, the same lesson ConsumeDeviceFused's
  // plane_ok carries: -DNDEBUG compiles an assert out, and a server/worker renderer-order
  // disagreement would then read past the vector. Unlike the device-fused case this path
  // has a fallback that costs nothing in correctness — outgoing_d_/w_ are still in the
  // batch, and the loop below can project them itself — so a mismatch logs once and falls
  // through instead of dropping the batch.
  if (!data.projected_.empty()) {
    const bool shape_ok = renderer_index_ < data.projected_.size();
    if (!shape_ok) {
      if (!logged_projected_mismatch_) {
        ILOG_ERROR(logger_,
                   "RenderConsumer: worker-projected batch carries {} renderer(s) but this consumer is renderer "
                   "{} — server/worker renderer order disagree; falling back to this consumer's own projection "
                   "for this batch",
                   data.projected_.size(), renderer_index_);
        logged_projected_mismatch_ = true;
      }
    } else {
      // proj=0: the worker did the projection. accum is still timed, as in ConsumeDeviceFused,
      // so consume_count_ and LogConsumeProfile's per-batch averages keep their meaning.
      auto t0 = std::chrono::steady_clock::now();
      const auto& pr = data.projected_[renderer_index_];
      const bool per_ray_wl = !pr.main_wl_.empty();
      const size_t main_n = pr.main_pixel_.size();
      if (main_n > 0) {
        if (per_ray_wl) {
          SpectrumToXyzPerRay(pr.main_wl_.data(), pr.main_w_.data(), pr.main_pixel_.data(), internal_xyz_.get(),
                              main_n);
        } else {
          SpectrumToXyz(data.curr_wl_, pr.main_w_.data(), pr.main_pixel_.data(), internal_xyz_.get(), main_n);
        }
      }
      total_intensity_ += pr.landed_weight_;
      const bool has_component = HasColorClasses() && !pr.main_component_.empty();
      if (has_component && main_n > 0) {
        AccumulateColorClassLanes(per_ray_wl, pr.main_wl_.data(), data.curr_wl_, pr.main_w_.data(),
                                  pr.main_component_.data(), pr.main_pixel_.data(), main_n);
      }
      const size_t overlap_n = pr.overlap_pixel_.size();
      if (overlap_n > 0) {
        // Pass 2 does NOT update total_intensity_ — preserves normalization (same rule as
        // the projecting branch below).
        if (per_ray_wl) {
          SpectrumToXyzPerRay(pr.overlap_wl_.data(), pr.overlap_w_.data(), pr.overlap_pixel_.data(),
                              internal_xyz_.get(), overlap_n);
        } else {
          SpectrumToXyz(data.curr_wl_, pr.overlap_w_.data(), pr.overlap_pixel_.data(), internal_xyz_.get(), overlap_n);
        }
        // On the globe every non-landed hit is a back-side hit; its share is also kept apart (see
        // internal_far_xyz_). Same inputs, same call, a second accumulator.
        if (internal_far_xyz_ != nullptr) {
          if (per_ray_wl) {
            SpectrumToXyzPerRay(pr.overlap_wl_.data(), pr.overlap_w_.data(), pr.overlap_pixel_.data(),
                                internal_far_xyz_.get(), overlap_n);
          } else {
            SpectrumToXyz(data.curr_wl_, pr.overlap_w_.data(), pr.overlap_pixel_.data(), internal_far_xyz_.get(),
                          overlap_n);
          }
        }
        if (has_component) {
          AccumulateColorClassLanes(per_ray_wl, pr.overlap_wl_.data(), data.curr_wl_, pr.overlap_w_.data(),
                                    pr.overlap_component_.data(), pr.overlap_pixel_.data(), overlap_n);
        }
      }
      consume_count_++;
      consume_accum_us_ += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
      return;
    }
  }

  auto t0 = std::chrono::steady_clock::now();
  // Resize pre-allocated buffers if needed (grow-only).
  // Use outgoing count for capacity — it's the upper bound for filtered rays.
  size_t outgoing_count = data.outgoing_w_.size();
  size_t needed = std::max(data.ray_seg_count_, outgoing_count);
  if (needed > buf_capacity_) {
    buf_capacity_ = needed;
    d_buf_ = std::make_unique<float[]>(buf_capacity_ * 3);
    w_buf_ = std::make_unique<float[]>(buf_capacity_);
    xy_buf_ = std::make_unique<int[]>(buf_capacity_ * 2);
    overlap_w_buf_ = std::make_unique<float[]>(buf_capacity_);
    // scrum-268.8 (DR-3): per-ray wavelength side-car, lock-step grow.
    wl_buf_ = std::make_unique<float[]>(buf_capacity_);
    overlap_wl_buf_ = std::make_unique<float[]>(buf_capacity_);
    // task-339.3: per-ray component mask side-cars. Gated on HasColorClasses()
    // so the pre-336 zero-config path stays at zero extra allocation (review
    // Minor #1). Once allocated, they follow the same grow-only capacity as
    // w_buf_ / overlap_w_buf_ / wl_buf_.
    if (HasColorClasses()) {
      comp_buf_ = std::make_unique<uint64_t[]>(buf_capacity_);
      overlap_comp_buf_ = std::make_unique<uint64_t[]>(buf_capacity_);
    }
  }

  // Design A: filter runs simulator-side (see doc/raypath/filter-architecture.md §2).
  // All rays in data.outgoing_* have already been filter-gated; the consumer
  // simply projects and accumulates. No per-Consume FilterSpec table needed.
  const auto proj_params = BuildProjParams(config_, rot_, short_pix_);

  // Copy pre-filtered outgoing rays into contiguous buffers (Design A:
  // simulator-side filter has already dropped non-matching rays).
  //
  // The original assertion here checked "batch traced ray segments =>
  // outgoing_w_ non-empty", but that property is NOT something Design A ever
  // promises: the simulator-side filter acts as an emit-gate, so an entire
  // Consume() batch having every candidate ray rejected (outgoing_* empty while
  // ray_seg_count_ is non-zero) is a legitimate tail event, not a malformed state — normal
  // per-batch pass rates are already well under 1% (see
  // doc/raypath/filter-architecture.md §4 "Empty-batch contract"). What Design A DOES
  // promise is the outgoing_d_/outgoing_w_ parallel-array sizing invariant
  // documented in sim_data.hpp: three direction floats per weight.
  assert(data.outgoing_d_.size() == 3 * data.outgoing_w_.size());
  size_t filtered_ray_num = outgoing_count;
  if (!data.outgoing_d_.empty()) {
    std::memcpy(d_buf_.get(), data.outgoing_d_.data(), filtered_ray_num * 3 * sizeof(float));
    std::memcpy(w_buf_.get(), data.outgoing_w_.data(), filtered_ray_num * sizeof(float));
  }
  // scrum-268.8 (DR-3): per-ray wavelength is supplied by Metal (and the CPU
  // path when it migrates). Empty vector → legacy per-batch curr_wl_ branch.
  bool per_ray_wl = !data.outgoing_wl_.empty();
  // scrum-268.8 (DR-3) anti-silent-fallback gate: an exit-seam batch carrying
  // outgoing rays but neither per-ray wavelength nor a valid per-batch curr_wl_
  // means the per-ray wl was dropped upstream (e.g. a commit-chunk / transport
  // path that forgot to carry outgoing_wl_, as in a101c53e). The fallback below
  // would silently render a flat, illuminant-independent spectrum — exactly the
  // bug that hid for an entire scrum. Fail loud instead. CPU/legacy and
  // discrete-wl paths set a real curr_wl_ (≥380) and never trip this.
  if (!per_ray_wl && !data.outgoing_d_.empty() && data.curr_wl_ < 1.0f) {
    ILOG_ERROR(logger_,
               "RenderConsumer: {} outgoing rays with no per-ray wavelength and curr_wl_={:.1f} (<1) — "
               "per-ray wavelength was dropped upstream (scrum-268.8)",
               data.outgoing_d_.size() / 3, data.curr_wl_);
    assert(false && "scrum-268.8: per-ray wavelength dropped before consumer");
  }
  if (per_ray_wl) {
    assert(data.outgoing_wl_.size() == filtered_ray_num && "outgoing_wl_ size must match outgoing_w_ when present");
    std::memcpy(wl_buf_.get(), data.outgoing_wl_.data(), filtered_ray_num * sizeof(float));
  }
  // task-339.3: gather per-ray component masks alongside wavelengths.
  bool has_lanes = HasColorClasses();
  bool has_component = has_lanes && !data.outgoing_component_.empty();
  if (has_component) {
    assert(data.outgoing_component_.size() == filtered_ray_num &&
           "outgoing_component_ size must match outgoing_w_ when present");
    std::memcpy(comp_buf_.get(), data.outgoing_component_.data(), filtered_ray_num * sizeof(uint64_t));
  } else if (has_lanes && filtered_ray_num > 0 && !logged_missing_component_) {
    // Non-fatal (issue.md non-goal: GPU device-side lane accumulation is out of
    // scope for 336.2). Log once so silent zero-lane data during a colored
    // config still leaves an actionable trace.
    ILOG_WARN(logger_,
              "RenderConsumer: raypath_color configured but this batch carries no "
              "outgoing_component_ (empty vector) — component lanes will not accumulate for "
              "this batch. Most likely a GPU backend that has not been extended for lane "
              "delivery yet (see scrum-3c).");
    logged_missing_component_ = true;
  }

  // Single-pass per-ray projection: dispatch to ProjectExitToPixel, split
  // hits into "main" (bump_landed=true → drives landed_weight) vs "overlap"
  // (bump_landed=false → dual-write for dual-fisheye seam ring). Each batch
  // then flows through the existing SpectrumToXyz batch interface — Pass 2
  // stays as a second SpectrumToXyz call to preserve the legacy
  // normalization contract (overlap contributions do NOT enter total_intensity_).
  const int w_res = config_.resolution_[0];
  const int h_res = config_.resolution_[1];
  size_t main_n = 0;
  size_t overlap_n = 0;
  float landed_weight = 0.0f;
  // The projection / clip / main-vs-overlap decision is ProjectAndClassifyRay — the same
  // function the worker-side sidecar is built with — so the branch above and this loop
  // cannot disagree about which pixel a ray lands in or which ring it belongs to; only
  // the storage differs.
  for (size_t i = 0; i < filtered_ray_num; ++i) {
    ProjectAndClassifyRay(proj_params, w_res, h_res, d_buf_[i * 3 + 0], d_buf_[i * 3 + 1], d_buf_[i * 3 + 2],
                          [&, i](int pixel, bool is_main, float hit_weight) {
                            if (is_main) {
                              xy_buf_[main_n] = pixel;
                              // Read w_buf_[i] before this write: main_n <= i, and when they are
                              // equal this is the slot being read.
                              const float w_i = w_buf_[i];
                              w_buf_[main_n] = w_i * hit_weight;
                              if (per_ray_wl) {
                                wl_buf_[main_n] = wl_buf_[i];
                              }
                              // Parallel compaction of the component mask. main_n <= i
                              // (same in-place-compaction invariant that lets w_buf_[main_n] =
                              // w_buf_[i] be safe here).
                              if (has_component) {
                                comp_buf_[main_n] = comp_buf_[i];
                              }
                              landed_weight += w_i * hit_weight;
                              ++main_n;
                            } else {
                              // Overlap ring uses dedicated side-arrays so main-batch data is not
                              // clobbered before it hits SpectrumToXyz.
                              // A globe back-side hit lands here too (bump_landed = false), with
                              // its fade weight; the dual-fisheye ring's weight is 1.
                              overlap_w_buf_[overlap_n] = w_buf_[i] * hit_weight;
                              if (per_ray_wl) {
                                overlap_wl_buf_[overlap_n] = wl_buf_[i];
                              }
                              if (has_component) {
                                overlap_comp_buf_[overlap_n] = comp_buf_[i];
                              }
                              // Reuse the tail of xy_buf_ for overlap pixels (main uses the head).
                              // Safe because filtered_ray_num is the shared upper bound and both
                              // main_n and overlap_n are bounded by hit.count * filtered_ray_num.
                              xy_buf_[filtered_ray_num + overlap_n] = pixel;
                              ++overlap_n;
                            }
                          });
  }
  auto t2 = std::chrono::steady_clock::now();

  if (per_ray_wl) {
    SpectrumToXyzPerRay(wl_buf_.get(), w_buf_.get(), xy_buf_.get(), internal_xyz_.get(), main_n);
  } else {
    SpectrumToXyz(data.curr_wl_, w_buf_.get(), xy_buf_.get(), internal_xyz_.get(), main_n);
  }
  total_intensity_ += landed_weight;
  // task-339.3: fan the same batch into per-color-class Y-lanes. Shares the
  // wl / w / xy inputs of the SpectrumToXyz(PerRay) call above → same
  // exposure, same projection, same rounding (issue.md shared-exposure hard
  // invariant).
  if (has_component) {
    AccumulateColorClassLanes(per_ray_wl, wl_buf_.get(), data.curr_wl_, w_buf_.get(), comp_buf_.get(), xy_buf_.get(),
                              main_n);
  }

  if (overlap_n > 0) {
    // Pass 2 does NOT update total_intensity_ — preserves normalization.
    if (per_ray_wl) {
      SpectrumToXyzPerRay(overlap_wl_buf_.get(), overlap_w_buf_.get(), xy_buf_.get() + filtered_ray_num,
                          internal_xyz_.get(), overlap_n);
    } else {
      SpectrumToXyz(data.curr_wl_, overlap_w_buf_.get(), xy_buf_.get() + filtered_ray_num, internal_xyz_.get(),
                    overlap_n);
    }
    // The globe's back-side share, kept apart — the same rule as the worker-projected branch above.
    if (internal_far_xyz_ != nullptr) {
      if (per_ray_wl) {
        SpectrumToXyzPerRay(overlap_wl_buf_.get(), overlap_w_buf_.get(), xy_buf_.get() + filtered_ray_num,
                            internal_far_xyz_.get(), overlap_n);
      } else {
        SpectrumToXyz(data.curr_wl_, overlap_w_buf_.get(), xy_buf_.get() + filtered_ray_num, internal_far_xyz_.get(),
                      overlap_n);
      }
    }
    // task-339.3: overlap ring lane accumulation, symmetric with main pass.
    if (has_component) {
      AccumulateColorClassLanes(per_ray_wl, overlap_wl_buf_.get(), data.curr_wl_, overlap_w_buf_.get(),
                                overlap_comp_buf_.get(), xy_buf_.get() + filtered_ray_num, overlap_n);
    }
  }

  auto t3 = std::chrono::steady_clock::now();

  consume_count_++;
  consume_proj_us_ += std::chrono::duration<double, std::micro>(t2 - t0).count();
  consume_accum_us_ += std::chrono::duration<double, std::micro>(t3 - t2).count();
}

// task-339.3: per-ray → per-color-class Y scatter. For each ray we evaluate
// every class's predicate (any / all) against the ray's raw component mask and,
// on match, add the ray's Y into that class's lane. Overlap (a ray satisfies
// multiple classes) is intentional: each class independently accumulates,
// which is exactly what makes rule-lanes the source of AND (cross-layer via
// `all`) and overlap (compositor at 339.4).
//
// referenced_mask_ short-circuit: a ray whose masked bits intersect no class
// cannot satisfy any predicate. Safe for `any` (mask & bits == 0 → false) and
// safe for `all` because the empty-member class guard (bits == 0 → skip)
// prevents the vacuous-truth case (mask & 0 == 0 == 0 would otherwise fire).
void RenderConsumer::AccumulateColorClassLanes(bool per_ray_wl, const float* wl_buf, float curr_wl, const float* w_buf,
                                               const uint64_t* comp_buf, const int* xy_buf, size_t num) {
  if (num == 0 || !HasColorClasses()) {
    return;
  }
  uint64_t ref_mask = class_table_.referenced_mask_;
  // Bound by lane_y_.size() (the allocated-lanes source of truth) — NOT
  // class_table_.classes_.size() — to match PrepareSnapshot()/Reset() and stay
  // safe if the two ever decouple (e.g. lane_pixel_count_ == 0 leaves lane_y_
  // empty while HasColorClasses() is still true). lane_y_ is either empty or
  // sized to classes_.size(), so classes_[c] stays in range for every c here.
  size_t class_count = lane_y_.size();
  for (size_t i = 0; i < num; ++i) {
    uint64_t mask = comp_buf[i];
    if (class_table_.program_.enabled) {
      const auto n = static_cast<unsigned>(class_table_.classes_.size());
      const auto decision = AssignColor(class_table_.program_, static_cast<unsigned>(mask), n);
      const size_t pixel = static_cast<size_t>(xy_buf[i]);
      const float wavelength = per_ray_wl ? wl_buf[i] : curr_wl;
      if (decision.winner == n) {
        float xyz[3]{};
        SpectrumToXyz(wavelength, w_buf + i, nullptr, xyz);
        for (size_t j = 0; j < 3; ++j)
          lane_y_[n + j][pixel] += xyz[j];
      } else {
        conflicts_[decision.winner] |= decision.tied;
        lane_y_[decision.winner][pixel] += SpectrumToYSingle(wavelength, w_buf[i]);
      }
      continue;
    }
    if ((mask & ref_mask) == 0) {
      continue;
    }
    float wl_i = per_ray_wl ? wl_buf[i] : curr_wl;
    float y = SpectrumToYSingle(wl_i, w_buf[i]);
    if (y == 0.0f) {
      continue;
    }
    size_t pidx = static_cast<size_t>(xy_buf[i]);
    for (size_t c = 0; c < class_count; ++c) {
      const auto& cls = class_table_.classes_[c];
      uint64_t bits = cls.member_bits_;
      if (bits == 0) {
        // Defensive: an empty-member class never contributes energy. Guards
        // the `all` vacuous-truth trap (`mask & 0 == 0 == bits` would be
        // trivially satisfied by every ray). `any` is already safe here
        // (mask & 0 == 0), but treating both branches uniformly removes a
        // silent asymmetry a future reader could easily miss.
        continue;
      }
      bool satisfied = (cls.combine_ == ColorClassCombine::kAny) ? ((mask & bits) != 0) : ((mask & bits) == bits);
      if (satisfied) {
        lane_y_[c][pidx] += y;
      }
    }
  }
}

void RenderConsumer::LogConsumeProfile() const {
  if (consume_count_ == 0) {
    return;
  }
  double avg_proj = consume_proj_us_ / static_cast<double>(consume_count_);
  double avg_accum = consume_accum_us_ / static_cast<double>(consume_count_);
  double avg_total = avg_proj + avg_accum;
  ILOG_INFO(logger_, "Consume profile: {} batches, avg {:.1f}us (proj {:.1f}us {:.0f}% + accum {:.1f}us {:.0f}%)",
            consume_count_, avg_total, avg_proj, avg_proj / avg_total * 100, avg_accum, avg_accum / avg_total * 100);
}

// See doc/rendering/ev-pipeline-architecture.md §2.2
// See doc/rendering/accumulator-consumer-architecture.md §4.2 (two-phase snapshot protocol, Phase 1).
void RenderConsumer::PrepareSnapshot() {
  size_t total = static_cast<size_t>(config_.resolution_[0]) * config_.resolution_[1] * 3u;
  // Borrow a FRESH buffer for this snapshot instead of rewriting the previous one:
  // whoever holds the previous snapshot (a published ResultFrame, and through it any
  // C-API reader) co-owns that buffer, so writing into it here is precisely the
  // tearing this task removes. The loop below writes every element, so the borrowed
  // buffer's prior contents are irrelevant.
  snapshot_xyz_ = xyz_pool_->Acquire(total);
  // The one narrowing on the whole path: the double running sum becomes the float
  // the readers see, rounded once here rather than once per ray.
  for (size_t i = 0u; i < total; ++i) {
    snapshot_xyz_[i] = static_cast<float>(internal_xyz_[i]);
  }
  if (internal_far_xyz_ != nullptr) {
    for (size_t i = 0u; i < total; ++i) {
      snapshot_far_xyz_[i] = static_cast<float>(internal_far_xyz_[i]);
      // Taken in double, then narrowed once: a difference of two already-rounded floats would put
      // the rounding of the TOTAL into a near side that may be much smaller than it.
      snapshot_near_xyz_[i] = static_cast<float>(internal_xyz_[i] - internal_far_xyz_[i]);
    }
  }
  snapshot_intensity_ = total_intensity_;
  snapshot_emitted_energy_ = total_emitted_energy_;
  // task-339.3: shadow per-class lanes into snapshot_lane_y_ under the same
  // two-phase snapshot protocol, narrowed the same way as the plane above.
  // PostSnapshot is not touched: lanes carry raw Y, no EV/sRGB conversion
  // (compositor multiplies by ExposureScale()).
  snapshot_conflicts_ = conflicts_;
  for (size_t c = 0; c < lane_y_.size(); ++c) {
    if (lane_pool_)
      snapshot_lane_y_[c] = lane_pool_->Acquire(lane_pixel_count_);
    const double* src = lane_y_[c].get();
    float* dst = snapshot_lane_y_[c].get();
    for (size_t p = 0; p < lane_pixel_count_; ++p) {
      dst[p] = static_cast<float>(src[p]);
    }
  }
}

// See doc/rendering/accumulator-consumer-architecture.md §4.2 (Phase 1.5 — runs outside consumer_mutex_).
void RenderConsumer::CountEffectivePixels() {
  int total_pix = config_.resolution_[0] * config_.resolution_[1];
  int count = 0;
  const float* xyz = snapshot_xyz_.get();
  for (int i = 0; i < total_pix; i++) {
    if (xyz[i * 3] != 0 || xyz[i * 3 + 1] != 0 || xyz[i * 3 + 2] != 0) {
      count++;
    }
  }
  effective_pix_ = std::max(count, 1);
}

// The annotation layers, made blend-ready once per snapshot. Shared by the two places that draw
// them — the fused pixel loop in PostSnapshot and its zero-scale exit — so a layer exists for one
// exactly when it exists for the other. Nothing here reads the exposure: every input is a mask the
// consumer already holds plus that mask's configured appearance.
RenderConsumer::AnnotationLayers RenderConsumer::BuildAnnotationLayers() const {
  const int total_pix = config_.resolution_[0] * config_.resolution_[1];
  AnnotationLayers layers;

  // The celestial-horizon annotation. Gated here rather than at build time — see the member's
  // declaration. Its colour comes from the file-scope kOutlineSrgb / kOutlineAlpha, converted here
  // because this blend happens in LINEAR RGB — same domain and same place in the chain as the
  // background term in the pixel loop, which is the repo's standing rule for anything added to
  // radiance before the transfer curve.
  //
  // `config_.horizon_` alone, NOT ORed with horizon_label_: whether the LINE is painted is this
  // flag's own question. The label half is independent of it and is decided in PaintLabels().
  layers.paint_outline = config_.horizon_ && horizon_mask_.size() == static_cast<size_t>(total_pix);
  SrgbToLinearRgb(kOutlineSrgb, layers.outline_rgb);

  // The angular-distance circles and the coordinate grid (parallels + meridians). Unlike the
  // horizon these carry their own appearance (GridLineParam::opacity_ / color_), so the pre-pass
  // below converts each line's colour to linear once instead of per pixel. `width_` is read and
  // round-tripped but has no effect: the mask generator derives its own half-width from the local
  // gradient and takes no width input.
  //
  // The colour is per line, so the masks are per line too, and a pixel on two circles is blended
  // twice — which is what the preview shader's loop already does, in this same order.
  //
  // Turn one family's (mask, GridLineParam) pairs into blend-ready layers: drop the degenerate and
  // the fully transparent, convert each line's sRGB colour to linear once. Shared by all three
  // families — they differ only in which list they read, never in how a line becomes a layer.
  const auto collect_layers = [total_pix](const std::vector<std::vector<uint8_t>>& masks,
                                          const std::vector<GridLineParam>& lines, std::vector<LineLayer>& out) {
    for (size_t k = 0; k < masks.size() && k < lines.size(); ++k) {
      if (masks[k].size() != static_cast<size_t>(total_pix)) {
        continue;  // degenerate view: ComputeOverlay returned an empty mask
      }
      const float alpha = std::clamp(lines[k].opacity_, 0.0f, 1.0f);
      if (alpha <= 0.0f) {
        continue;
      }
      LineLayer layer{ masks[k].data(), { 0.0f, 0.0f, 0.0f }, alpha };
      SrgbToLinearRgb(lines[k].color_, layer.rgb);
      out.push_back(layer);
    }
  };

  // The coordinate grid — parallels then meridians, both under the angular-distance circles.
  // One list, not two: the blend loop treats every line identically, and the two families' order
  // relative to each other is unobservable (they share an appearance model and a blend operator).
  //
  // Each family's own line switch gates it HERE and only here, the same place and for the same
  // reason `config_.horizon_` gates the outline above: the masks and the label anchors are built
  // regardless (RebuildLineFamilyMasks / RebuildAngularDistMasks read the angle list, never these
  // flags), so a family with its line switched off still contributes its numbers through
  // PaintLabels. That is the whole point of the flags — before them, "no lines" could only be said
  // by emptying the angle list, which took the labels with it.
  layers.grid.reserve(elevation_masks_.size() + longitude_masks_.size());
  if (config_.elevation_grid_line_) {
    collect_layers(elevation_masks_, config_.elevation_grid_, layers.grid);
  }
  if (config_.longitude_grid_line_) {
    collect_layers(longitude_masks_, config_.longitude_grid_, layers.grid);
  }

  layers.angular_dist.reserve(angular_dist_masks_.size());
  if (config_.angular_dist_grid_line_) {
    collect_layers(angular_dist_masks_, config_.angular_dist_grid_, layers.angular_dist);
  }
  // The axis-referenced circles, a layer of their own so their place in the order is explicit:
  // above the sun circles, below the outline — see the blend loop.
  layers.view_dist.reserve(view_dist_masks_.size());
  if (config_.view_dist_grid_line_) {
    collect_layers(view_dist_masks_, config_.view_dist_grid_, layers.view_dist);
  }

  // The globe's far side: the same families through the same gates and the same collect_layers;
  // CompositeAnnotations scales each layer's alpha per pixel by the far side's fade weight. Nothing here unless
  // ComputeOverlay produced a weight (globe, globe_back_fade_ > 0).
  if (globe_far_weight_.size() == static_cast<size_t>(total_pix)) {
    if (config_.elevation_grid_line_) {
      collect_layers(elevation_far_masks_, config_.elevation_grid_, layers.far_grid);
    }
    if (config_.longitude_grid_line_) {
      collect_layers(longitude_far_masks_, config_.longitude_grid_, layers.far_grid);
    }
    if (config_.angular_dist_grid_line_) {
      collect_layers(angular_dist_far_masks_, config_.angular_dist_grid_, layers.far_angular_dist);
    }
    if (config_.view_dist_grid_line_) {
      collect_layers(view_dist_far_masks_, config_.view_dist_grid_, layers.far_view_dist);
    }
    layers.paint_far_outline = config_.horizon_ && horizon_far_mask_.size() == static_cast<size_t>(total_pix);
  }

  // The ring markers, on top of everything else — the layer order the preview shader uses
  // (overlayAuxLines draws them last). No mask: the ring is a circle of a config-named radius
  // around a single point, so the per-pixel test is a distance comparison, which is cheaper than a
  // W*H buffer that would have to be rebuilt whenever the radius moved.
  //
  // ARBITRATION between the two ways a config can ask for markers, and the ONLY place in the tree
  // that decides it. A non-empty markers_ wins outright; zenith_nadir_ is consulted only when
  // markers_ is empty. It happens HERE, at the consumer, rather than in either JSON decoder,
  // because RenderConfig has three producers (this file's own callers, config_manager.cpp,
  // scene_json_to_config.cpp) and a rule applied by producers is a rule each of them can forget.
  //
  // Not a merge: a config that lists markers is describing its whole marker set, and quietly
  // adding two more rings from a legacy field it also carries would draw something nobody asked
  // for. Emptiness is the only absence signal there is, so an explicit `"markers": []` beside a
  // `"zenith_nadir"` falls back to the legacy pair — a vector cannot tell "key absent" from "key
  // present and empty", and recording a "was the key seen" bit would push a JSON-parsing detail
  // into a struct that two of its three producers build with no JSON at all.
  if (!config_.markers_.empty()) {
    layers.marker_alpha = std::clamp(config_.markers_opacity_, 0.0f, 1.0f);
    layers.marker_radius_px = config_.markers_radius_px_;
    layers.markers.reserve(config_.markers_.size());
    for (const auto& m : config_.markers_) {
      if (!m.enabled_) {
        continue;
      }
      MarkerLayer layer{ marker_points_[static_cast<size_t>(m.id_)], { 0.0f, 0.0f, 0.0f } };
      SrgbToLinearRgb(m.color_, layer.rgb);
      layers.markers.push_back(layer);
    }
  } else if (config_.zenith_nadir_.enabled_) {
    // The legacy pair, expressed in the same terms. Deliberately the SAME arithmetic in the same
    // order as the branch above and as the code this replaced: one clamp of the same opacity, one
    // sRGB conversion of the same colour, then zenith before nadir. That is what makes a
    // zenith_nadir-only config render the identical bytes rather than merely a similar picture —
    // the per-pixel work is one loop over two entries where it used to be two ifs, and no
    // floating-point operation is added, removed or reordered.
    layers.marker_alpha = std::clamp(config_.zenith_nadir_.opacity_, 0.0f, 1.0f);
    layers.marker_radius_px = config_.zenith_nadir_.radius_px_;
    float rgb[3]{ 0.0f, 0.0f, 0.0f };
    SrgbToLinearRgb(config_.zenith_nadir_.color_, rgb);
    layers.markers.push_back({ marker_points_[annotation::kMarkerZenith], { rgb[0], rgb[1], rgb[2] } });
    layers.markers.push_back({ marker_points_[annotation::kMarkerNadir], { rgb[0], rgb[1], rgb[2] } });
  }
  // A coarse gate on entering the per-pixel work at all; each point's own `valid` is still tested
  // individually per pixel, because opposite world directions cannot both be on a canvas that is
  // not full-sky.
  layers.paint_marker =
      std::any_of(layers.markers.begin(), layers.markers.end(), [](const MarkerLayer& l) { return l.point.valid; });
  // Sized once so the ring test costs no allocation per pixel; every entry is (re)written before
  // it is read, under the same `paint_marker` guard.
  layers.on_marker_ring.assign(layers.markers.size(), 0);
  return layers;
}

// The annotation composite for ONE pixel, over whatever `rgb` already holds in linear RGB. This is
// the single implementation both frame paths call: the fused pixel loop hands it the pixel's
// exposed colour with its background already added, the zero-scale exit hands it the tone's
// zero-energy colour, and the layers, their order and their blend are the same object either way.
// A second copy of this loop "kept in step" with the first is exactly what this method exists not
// to have — test_render_consumer_intensity_independence.cpp holds the two paths to the same bytes.
//
// After the background (the line is drawn ON the sky, not under it), before the clamp, and in
// linear — the same three constraints the background term satisfies.
//
// The layer order is the preview shader's own (grid -> sun circles -> horizon -> zenith/nadir,
// overlayAuxLines in preview_renderer.cpp); the two paths have to agree about which line wins
// where they cross.
//
// `layers` is not const because the marker-ring scratch it carries is written here, per pixel.
void RenderConsumer::CompositeAnnotations(AnnotationLayers& layers, int i, bool print_mode, float rgb[3]) const {
  // Half the ring's thickness. The same 1.5 px the level-set mask generator lands on for a field
  // that changes by one unit per pixel (LevelSetMaskFromField: clamp(|grad|, 1e-4, 2) * 1.5), and
  // the distance to a fixed point IS such a field — its gradient is a unit vector everywhere. Not
  // a separately chosen number: the markers are the same thickness as every other annotation.
  constexpr float kMarkerHalfWidthPx = 1.5f;
  const bool paint_outline = layers.paint_outline && horizon_mask_[static_cast<size_t>(i)] != 0;
  // Resolved once per pixel rather than per channel: the ring test does not depend on j. The
  // pixel's coordinates are recovered inside the guard so the default (markers off) path pays
  // for neither the division nor the modulo.
  if (layers.paint_marker) {
    const int width_px = config_.resolution_[0];
    const auto px = static_cast<float>(i % width_px);
    const auto py = static_cast<float>(i / width_px);
    for (size_t m = 0; m < layers.markers.size(); ++m) {
      const annotation::CanvasPoint& p = layers.markers[m].point;
      // `valid` first, and per point: a default-constructed CanvasPoint sits at (0, 0), so a
      // point that missed the canvas would otherwise draw a ring in the corner for a direction
      // the picture does not contain.
      layers.on_marker_ring[m] = static_cast<uint8_t>(
          p.valid && std::fabs(std::hypot(px - p.px, py - p.py) - layers.marker_radius_px) < kMarkerHalfWidthPx);
    }
  }
  // The globe's far side first, so every near-side layer below wins a pixel both touch — the
  // preview shader's order (overlayAuxLines: far curves, then near curves, then markers). Each
  // layer's alpha is scaled by the far side's fade weight at this pixel. All four lists are empty
  // off the globe or at globe_back_fade_ 0, so this whole block is then a no-op and the bytes below
  // are what they were before it existed.
  if (!layers.far_grid.empty() || !layers.far_angular_dist.empty() || !layers.far_view_dist.empty() ||
      layers.paint_far_outline) {
    const float w = globe_far_weight_[static_cast<size_t>(i)];
    const bool far_outline = layers.paint_far_outline && horizon_far_mask_[static_cast<size_t>(i)] != 0;
    for (int j = 0; j < 3; j++) {
      for (const auto* family : { &layers.far_grid, &layers.far_angular_dist, &layers.far_view_dist }) {
        for (const auto& layer : *family) {
          if (layer.mask[i] != 0) {
            rgb[j] = BlendAnnotation(rgb[j], layer.alpha * w, layer.rgb[j], print_mode);
          }
        }
      }
      if (far_outline) {
        rgb[j] = BlendAnnotation(rgb[j], kOutlineAlpha * w, layers.outline_rgb[j], print_mode);
      }
    }
  }
  for (int j = 0; j < 3; j++) {
    for (const auto& layer : layers.grid) {
      if (layer.mask[i] != 0) {
        rgb[j] = BlendAnnotation(rgb[j], layer.alpha, layer.rgb[j], print_mode);
      }
    }
    for (const auto& layer : layers.angular_dist) {
      if (layer.mask[i] != 0) {
        rgb[j] = BlendAnnotation(rgb[j], layer.alpha, layer.rgb[j], print_mode);
      }
    }
    // The view circles sit directly above the sun circles they are the twin of and below the
    // outline, so the horizon still wins over every ring family — the same relation the sun
    // circles already had to it.
    for (const auto& layer : layers.view_dist) {
      if (layer.mask[i] != 0) {
        rgb[j] = BlendAnnotation(rgb[j], layer.alpha, layer.rgb[j], print_mode);
      }
    }
    if (paint_outline) {
      rgb[j] = BlendAnnotation(rgb[j], kOutlineAlpha, layers.outline_rgb[j], print_mode);
    }
    // One independent blend per layer rather than one on the union, matching the shader: where
    // two rings overlap it composites both, and so does this. In list order, which for the
    // legacy pair is zenith then nadir — the order the two hardcoded ifs this replaced had.
    if (layers.paint_marker) {
      for (size_t m = 0; m < layers.markers.size(); ++m) {
        if (layers.on_marker_ring[m] != 0) {
          rgb[j] = BlendAnnotation(rgb[j], layers.marker_alpha, layers.markers[m].rgb[j], print_mode);
        }
      }
    }
  }
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void RenderConsumer::PostSnapshot() {
  int total_pix = config_.resolution_[0] * config_.resolution_[1];
  // Resolved here, at the top, because BOTH early exits below need it as well as the pixel loop:
  // the zero-energy colour is the paper under kPrint, so "the simulation has produced nothing yet"
  // must not fall through to a black frame (AC5).
  const bool print_mode = config_.tone_ == RenderConfig::kPrint;
  // Fresh borrow for the same reason PrepareSnapshot takes one (the previous mono
  // image belongs to the previously published frame). Taken before the early-out below
  // so BOTH exits hand the frame a buffer this snapshot owns.
  snapshot_image_buffer_ = image_pool_->Acquire(static_cast<size_t>(std::max(total_pix, 0)) * 3u);
  if (total_pix <= 0 || snapshot_intensity_ <= 0) {
    FillZeroEnergyImage(snapshot_image_buffer_.get(), static_cast<size_t>(std::max(total_pix, 0)), print_mode,
                        config_.paper_, config_.display_mode_);
    return;
  }

  // Intensity scaling uses config_.intensity_factor_ (from CLI JSON / CommitConfig snapshot).
  // GUI rendering uses a separate path: exposure_offset → shader uniform (see app_panels.cpp).
  // The scale expression lives in ExposureScale(), the single source shared with the
  // compositor. Its guard is on the emitted-energy denominator,
  // a different quantity from the snapshot_intensity_ tested above, so ask it for
  // the value and test that — restating its guard here would be two conditions
  // free to drift apart.
  float scale = ExposureScale();
  if (scale <= 0.0f) {
    // No exposure — `intensity_factor: 0` is the way a config says "the grid only, no light" —
    // but the annotations are geometry, not light, and are drawn all the same. Every pixel starts
    // at the tone's zero-energy colour, which is what the loop below produces for a pixel that
    // carries no energy and no sky (screen: black, print: the paper). NOT the configured
    // background: this exit is "nothing was exposed", and a background painted where the sky
    // would be is what the exposed path does, not the zero-energy frame.
    AnnotationLayers layers = BuildAnnotationLayers();
    float zero_energy[3];
    ZeroEnergyLinearRgb(print_mode, config_.paper_, zero_energy);
    ApplyDisplayMode(config_.display_mode_, print_mode, zero_energy);
    for (int i = 0; i < total_pix; i++) {
      float rgb[3]{ zero_energy[0], zero_energy[1], zero_energy[2] };
      CompositeAnnotations(layers, i, print_mode, rgb);
      for (int j = 0; j < 3; j++) {
        rgb[j] = std::clamp(rgb[j], 0.0f, 1.0f);
        rgb[j] = LinearToSrgb(rgb[j]);
        snapshot_image_buffer_[i * 3 + j] = static_cast<uint8_t>(rgb[j] * 255);
      }
    }
    PaintLabels();
    return;
  }

  bool use_real_color = config_.ray_color_[0] < 0;
  // Defensive: a degenerate resolution leaves the mask empty (BuildVisibleMask's contract).
  // total_pix > 0 is already guaranteed above, so this only differs from `true` if the two
  // ever disagree about the pixel count.
  const bool masked_bg = visible_mask_.size() == static_cast<size_t>(total_pix);
  // The globe's far side, clipped on its own (far_visible_mask_). Only when the far side's share
  // was kept apart; otherwise every pixel takes the path it always took, byte for byte.
  const bool split_far = masked_bg && far_visible_mask_.size() == static_cast<size_t>(total_pix) &&
                         snapshot_near_xyz_ != nullptr && snapshot_far_xyz_ != nullptr;
  AnnotationLayers layers = BuildAnnotationLayers();

  // One pass per pixel, intermediates kept in registers. This used to be four
  // full-buffer passes (memcpy into a work buffer → scale → color transform →
  // LinearToSrgbBatch → narrow), which existed only because each pass needed a
  // mutable place to leave its output for the next one; snapshot_xyz_ itself
  // must survive untouched for GetRawXyzResult(). Every one of those passes was
  // element-wise, so fusing them reorders no floating-point operation and the
  // bytes produced here are identical to what the four-pass version produced —
  // the property test_render_consumer_post_snapshot_fusion.cpp holds this code
  // to, byte for byte and without tolerance. Keep it that way: each step below
  // must stay a per-element operation on a value that never round-trips through
  // a different precision.
  // Dispatched row-parallel via ParallelRows (core/parallel_rows.hpp), the same premise-checked
  // utility lens_proj_build.hpp/annotation_overlay.hpp already use for per-pixel-independent W*H
  // loops — every pixel here writes only its own bytes and reads only
  // snapshot_xyz_[i]/visible_mask_[i]/layers, so splitting by row cannot change the bytes produced.
  // ONE exception to "reads only": AnnotationLayers::on_marker_ring is reusable per-pixel SCRATCH
  // that CompositeAnnotations writes before reading, for the SAME pixel, to avoid a per-pixel
  // allocation (see its declaration in render.hpp) — sharing one `layers` across concurrently
  // executing row bands would race on it. Each band therefore gets its own copy of `layers`; the
  // copy is a handful of LineLayer/MarkerLayer entries (not per-pixel data) and happens once per
  // band, not once per pixel, so it does not reintroduce the per-pixel allocation the scratch
  // buffer exists to avoid.
  const int width_px = config_.resolution_[0];
  const int height_px = config_.resolution_[1];
  ParallelRows(height_px, static_cast<size_t>(total_pix), thread_budget_, [&](int row_begin, int row_end) {
    AnnotationLayers band_layers = layers;
    for (int row = row_begin; row < row_end; ++row) {
      for (int col = 0; col < width_px; ++col) {
        const int i = row * width_px + col;

        // Hoisted above the colour branch because print needs it there: under kPrint a masked-out pixel
        // is not "coloured, then cleared" but simply unexposed, so the same predicate that decides
        // whether the sky is painted decides how much ink lands. screen still consumes it below, at the
        // point in the chain it always did — the value is computed once per pixel either way, so no
        // arithmetic moved, only the declaration.
        const bool paint_bg = masked_bg ? visible_mask_[i] != 0 : true;
        // Whether this pixel's globe FAR direction passes its own clip. False whenever the far side
        // is not split out, which leaves every branch below exactly as it was.
        const bool far_paint = split_far && far_visible_mask_[i] != 0;

        // Which light this pixel shows. The near and far sides of a globe pixel are two sky
        // directions, each shown or hidden by its own clip:
        //   both shown   -> the total, read as is (NOT near + far re-added: the short circuit is
        //                   what keeps every unsplit pixel byte-identical to the unsplit path);
        //   near only    -> total minus the far side's share;
        //   far only     -> the far side's share;
        //   neither      -> irrelevant, cleared below exactly as before.
        // The background follows the NEAR side alone (paint_bg): the sky colour is the near
        // hemisphere's ground, and a far point seen through a clipped near one is drawn over black.
        // SYNC:globe-far-own-visibility — the preview shader makes the same four-way choice
        // (preview_renderer.cpp, far_pixel_visible). The raypath-colour composite does NOT: its
        // per-class lanes carry no near/far split, so ApplyCompositeBackground still clips a globe
        // pixel by its near side alone (a known gap, not a second rule).
        const float* src = snapshot_xyz_.get();
        if (split_far && paint_bg != far_paint) {
          src = paint_bg ? snapshot_near_xyz_.get() : snapshot_far_xyz_.get();
        }
        float xyz[3];
        for (int j = 0; j < 3; j++) {
          xyz[j] = src[i * 3 + j] * scale;
        }
        // Light reaches this pixel from at least one side. Equal to paint_bg whenever the far side
        // is not split out.
        const bool show_light = paint_bg || far_paint;

        float rgb[3];
        if (print_mode) {
          // Print is greyscale by construction (doc/rendering/print-mode-subtractive-ink.md §5): the gamut clip,
          // the XYZ->RGB matrix and the ray_color tint are all skipped, not because they are expensive
          // but because "which arc is this" cannot be carried by hue on paper at all — an ink whose
          // absorption is the complement of the light would make a neutral feature (a sun pillar, a
          // parhelic circle) vanish on a white sheet. What is taken is the same scalar the other two
          // branches would have started from: xyz[1], which is CIE Y already multiplied by scale.
          const float e = show_light ? xyz[1] : 0.0f;
          const float transmittance = InkTransmittance(InkOpticalDensity(e));
          for (int j = 0; j < 3; j++) {
            rgb[j] = config_.paper_[j] * transmittance;
          }
        } else if (use_real_color) {
          // Gamut clip → matrix multiply
          float clipped[3];
          GamutClipXyz(xyz, clipped);
          XyzToLinearRgb(clipped, rgb);
        } else {
          // Skip gamut clip; use D65 gray (luminance-only) → matrix multiply → ray_color tint.
          // Inline matrix multiply (no clamp before ray_color — clamp after bg blending below).
          float gray[3];
          for (int j = 0; j < 3; j++) {
            gray[j] = kWhitePointD65[j] * xyz[1];
          }
          for (int j = 0; j < 3; j++) {
            float v = 0;
            for (int k = 0; k < 3; k++) {
              v += gray[k] * kXyzToRgb[j * 3 + k];
            }
            rgb[j] = v * config_.ray_color_[j];
          }
        }

        // Background blending, then the annotations, then clamp, sRGB gamma and the narrowing
        // write. The gamma call is the scalar LinearToSrgb the old LinearToSrgbBatch looped
        // over element by element (color_space.cpp), not a different formula. The three
        // channel loops below are one per stage rather than one for all three stages; each
        // channel's own chain of operations is unchanged, and the channels never read each
        // other, so the bytes are the ones the single loop produced.
        //
        // The background is added only where the lens actually images visible sky
        // (visible_mask_, built once at construction). Outside that region — beyond the image
        // circle, or in the hemisphere `visible` excludes — painting it the sky colour would turn
        // e.g. a 180 deg fisheye render into a solid rectangle of background with an invisible
        // circle inside it. Clamp, gamma and the narrowing write still run for every pixel, so a
        // masked pixel goes through the identical chain.
        //
        // A masked pixel is also CLEARED of ray energy, below (478.2). Withholding the background
        // is not on its own enough to make `visible` a display clip: beyond the image circle no ray
        // can land, but inside it the excluded hemisphere is imaged normally and its rays deposit
        // energy like any other — measured at 89% (rectangular) to 99.8% (globe) of that region
        // carrying energy. Left alone they show up as lit pixels scattered through a black field.
        for (int j = 0; j < 3; j++) {
          // This whole block is the ADDITIVE operator's way of saying "what colour is this pixel's
          // ground", and kPrint answered that question already, up in the colour branch: paper times
          // transmittance, with a zero exposure wherever paint_bg is false. So print skipping it is not
          // an omission. There is no sky term to add either — background is the SKY and paper is the
          // SHEET, two fields on purpose, so that "print onto the default black background" is not a
          // reachable state at all.
          if (!print_mode) {
            if (masked_bg && !show_light) {
              // SYNC:visible-mask-zero — the display clip. component_compositor.cpp's
              // ApplyCompositeBackground carries the twin of this line for the raypath-colour path;
              // both read the SAME visible_mask_ buffer, so the predicate is single-sourced and only
              // the two applications of it need to stay in step. Guarded by masked_bg so a mask that
              // disagrees with the pixel count still falls back to "paint everything", which is the
              // fallback paint_bg above already takes.
              //
              // Placed before the annotation layers on purpose: a grid line or the horizon is drawn ON
              // the clipped region, over black, exactly as it is drawn over the background elsewhere.
              // The annotations run their own hemisphere policy (annotation_overlay.cpp's
              // VisibleForLabel), so what reaches here has already been admitted.
              rgb[j] = 0.0f;
            }
            if (paint_bg && config_.display_mode_ != RenderConfig::kDisplayChannelBr) {
              rgb[j] += config_.background_[j];
            }
          }
        }
        // B-R reads the exposed, visibility-clipped halo without sky. Normal alone adds sky;
        // annotations are drawn ON either image in their own colours.
        ApplyDisplayMode(config_.display_mode_, print_mode, rgb);
        CompositeAnnotations(band_layers, i, print_mode, rgb);
        for (int j = 0; j < 3; j++) {
          rgb[j] = std::clamp(rgb[j], 0.0f, 1.0f);
          rgb[j] = LinearToSrgb(rgb[j]);
          snapshot_image_buffer_[i * 3 + j] = static_cast<uint8_t>(rgb[j] * 255);
        }
      }  // col
    }  // row
  });

  // The text, last and outside the loop above. See PaintLabels' declaration for why it is not a
  // stage of that loop.
  PaintLabels();
}

// Every cached label anchor's text, blended into the finished sRGB image. Two halves: resolve each
// label's appearance from the family it belongs to, then rasterize and composite. See the
// declaration in render.hpp for why this is not a stage of PostSnapshot's fused loop.
void RenderConsumer::PaintLabels() {
  const int width_px = config_.resolution_[0];
  const int height_px = config_.resolution_[1];
  // Text is an annotation layer like the grid or the horizon, and takes the same tone branch: under
  // kPrint the glyphs are ink, so they darken the paper by their coverage and their own colour is
  // not read. This is why print needs no second palette for labels — see BlendAnnotation().
  const bool print_mode = config_.tone_ == RenderConfig::kPrint;
  if (width_px <= 0 || height_px <= 0 || snapshot_image_buffer_ == nullptr) {
    return;
  }

  // A label plus the appearance it inherits from the family it annotates. The colour and the
  // opacity are the FAMILY's own, never a label-specific value: a grid line at opacity 0 is
  // invisible and so are its numbers, and the GUI has behaved that way since it grew labels at all
  // (overlay_labels.cpp hands every label its family's colour and alpha). Making core independent
  // here would put a divergence between the two renderers back exactly where this layer removed
  // one. See render_config.hpp's *_label_ comment for the full statement.
  struct LabelDraw {
    const annotation::Label* label;
    float rgb[3];
    float alpha;
  };
  std::vector<LabelDraw> draws;

  // Turn one family's (labels, line list) pair into draws, dropping the ones whose line is fully
  // transparent. Mirrors PostSnapshot's collect_layers, and drops for the same reason: an alpha of
  // zero composites to a no-op, and skipping it up front also skips the rasterization.
  //
  // What it deliberately does NOT read is the family's LINE switch (elevation_grid_line_ and its
  // two siblings, or horizon_ for the block below). A label survives its line being switched off —
  // that is the independence the switches exist to make expressible — while it does not survive
  // its line being made transparent, because opacity is the appearance a label inherits. The two
  // look alike and are not: see render_config.hpp's *_label_ comment for why the second half is
  // deliberate rather than an omission.
  const auto collect = [&draws](const std::vector<annotation::Label>& labels, const std::vector<GridLineParam>& lines) {
    for (const annotation::Label& label : labels) {
      const auto index = static_cast<size_t>(label.index);
      if (label.index < 0 || index >= lines.size()) {
        continue;  // a label whose line has since left the config
      }
      const float alpha = std::clamp(lines[index].opacity_, 0.0f, 1.0f);
      if (alpha <= 0.0f) {
        continue;
      }
      LabelDraw draw{ &label, { 0.0f, 0.0f, 0.0f }, alpha };
      SrgbToLinearRgb(lines[index].color_, draw.rgb);
      draws.push_back(draw);
    }
  };
  collect(elevation_labels_, config_.elevation_grid_);
  collect(longitude_labels_, config_.longitude_grid_);
  collect(angular_dist_labels_, config_.angular_dist_grid_);
  collect(view_dist_labels_, config_.view_dist_grid_);
  // The horizon's, in the line's own fixed colour — it has no GridLineParam to read, and no
  // user-facing opacity knob either.
  {
    float horizon_rgb[3];
    SrgbToLinearRgb(kOutlineSrgb, horizon_rgb);
    for (const annotation::Label& label : horizon_labels_) {
      draws.push_back(LabelDraw{ &label, { horizon_rgb[0], horizon_rgb[1], horizon_rgb[2] }, kOutlineAlpha });
    }
  }
  if (draws.empty()) {
    return;
  }

  for (const LabelDraw& draw : draws) {
    const annotation::TextBitmap ink = annotation::RasterizeLabel(draw.label->text);
    if (ink.Empty()) {
      continue;
    }
    // The anchor is core's canvas pixel, rounded to the grid the glyphs were rasterized on; the
    // bitmap's offsets carry the centring (annotation_font.hpp).
    const int left_raw = static_cast<int>(std::lround(draw.label->px)) + ink.offset_x;
    const int top_raw = static_cast<int>(std::lround(draw.label->py)) + ink.offset_y;
    // Then push that rect inside the canvas, by the same rule and the same code the GUI's drawer
    // uses (util/label_viewport_clamp.hpp). An anchor is placed where its curve ENTERS the visible
    // region, which on a narrow field of view is the frame edge — so without this the glyph run
    // straddles the edge and the loop below silently drops the half that fell off. A label that
    // was already clear of the edges is returned unchanged, which is why this affects only the
    // rim: `left == left_raw` and `top == top_raw` everywhere else.
    const LabelPos placed = ClampLabelPosToViewport(
        LabelPos{ static_cast<float>(left_raw), static_cast<float>(top_raw) },
        LabelSize{ static_cast<float>(ink.width), static_cast<float>(ink.height) },
        LabelViewport{ 0.0f, 0.0f, static_cast<float>(width_px), static_cast<float>(height_px) });
    const int left = static_cast<int>(std::lround(placed.x));
    const int top = static_cast<int>(std::lround(placed.y));
    for (int row = 0; row < ink.height; ++row) {
      const int y = top + row;
      if (y < 0 || y >= height_px) {
        continue;
      }
      for (int col = 0; col < ink.width; ++col) {
        const int x = left + col;
        if (x < 0 || x >= width_px) {
          continue;
        }
        const uint8_t coverage = ink.coverage[static_cast<size_t>(row) * ink.width + col];
        if (coverage == 0) {
          continue;
        }
        // Coverage AND the family's opacity. A partially covered edge pixel of a half-transparent
        // line's label is exactly as translucent as the product says.
        const float a = draw.alpha * static_cast<float>(coverage) * (1.0f / 255.0f);
        const size_t base = (static_cast<size_t>(y) * static_cast<size_t>(width_px) + static_cast<size_t>(x)) * 3u;
        for (int j = 0; j < 3; ++j) {
          // Back to linear, blend, forward again. The main loop left these bytes sRGB-encoded, and
          // compositing in that domain would darken or lighten the mix depending on the
          // background — the same reason every other annotation layer blends before the transfer
          // curve rather than after it.
          const float dst = SrgbToLinear(static_cast<float>(snapshot_image_buffer_[base + j]) * (1.0f / 255.0f));
          const float mixed = std::clamp(BlendAnnotation(dst, a, draw.rgb[j], print_mode), 0.0f, 1.0f);
          snapshot_image_buffer_[base + j] = static_cast<uint8_t>(LinearToSrgb(mixed) * 255);
        }
      }
    }
  }
}

Result RenderConsumer::GetResult() const {
  return RenderResult{ config_.id_, config_.resolution_[0], config_.resolution_[1], snapshot_image_buffer_.get() };
}

// See doc/rendering/ev-pipeline-architecture.md §2.3
RawXyzResult RenderConsumer::GetRawXyzResult() const {
  int total_pix = config_.resolution_[0] * config_.resolution_[1];
  float per_pixel_intensity =
      total_pix > 0 ? static_cast<float>(snapshot_intensity_ / (static_cast<double>(kNormScale) * total_pix)) : 0.0f;
  // Note the asymmetry, which the C header documents for callers: the intensity
  // above is pre-divided into a per-pixel figure, while the emitted energy is
  // handed over raw. Raw is what a caller needs to reproduce ExposureScale()
  // itself (scale = intensity_factor · kNormScale · total_pix / emitted_energy);
  // pre-dividing it would only force every caller to multiply the divisor back.
  //
  // The relative branch's own divisor is published the same way and for the same reason: the
  // anchor is a radiance, this buffer is a radiance times a solid angle, and without the solid
  // angle a caller cannot get from one to the other. `anchor_l99_sky_` is filled in by
  // ServerImpl::DoSnapshot (it belongs to the session, not to this renderer); this one is ours.
  RawXyzResult r{ config_.id_,
                  config_.resolution_[0],
                  config_.resolution_[1],
                  snapshot_xyz_.get(),
                  per_pixel_intensity,
                  config_.intensity_factor_,
                  {},
                  {},
                  effective_pix_,
                  static_cast<float>(snapshot_emitted_energy_) };
  r.axis_solid_angle_ = AxisSolidAngle();
  return r;
}

// See doc/rendering/ev-pipeline-architecture.md §3.2
// See doc/rendering/accumulator-consumer-architecture.md §3.1 (reset path).
void RenderConsumer::Reset() {
  total_intensity_ = 0;
  snapshot_intensity_ = 0;
  total_emitted_energy_ = 0;
  snapshot_emitted_energy_ = 0;
  effective_pix_ = 0;
  auto buf_size = static_cast<size_t>(config_.resolution_[0]) * config_.resolution_[1] * 3;
  std::fill_n(internal_xyz_.get(), buf_size, 0.0);
  if (internal_far_xyz_ != nullptr) {
    std::fill_n(internal_far_xyz_.get(), buf_size, 0.0);
  }
  // task-339.3: zero per-class lanes; snapshot_lane_y_ is not zeroed here
  // (PrepareSnapshot will overwrite it, mirroring snapshot_xyz_).
  std::fill(conflicts_.begin(), conflicts_.end(), 0u);
  for (auto& lane : lane_y_) {
    std::fill_n(lane.get(), lane_pixel_count_, 0.0);
  }
  // snapshot_xyz_ not zeroed: PrepareSnapshot rebuilds it from internal_xyz_
  // into a freshly borrowed buffer (element-wise double->float narrowing over
  // every element), so its previous contents never matter.
  // has_ever_consumed_ = false (set in Stop) ensures the frame's xyz results report has_valid_data_=false
  // until new data arrives, preventing stale snapshot reads.
}

// See doc/rendering/accumulator-consumer-architecture.md §5.3 (ResetWith path — layout fields guaranteed identical).
void RenderConsumer::ResetWith(const RenderConfig& new_config, const SunParam& new_sun) {
  // NeedsRebuild guarantees layout fields (resolution, lens, view, visible, filter) are identical,
  // so assigning the full config is safe — layout-derived state (rot_, buffers) stays valid.
  config_ = new_config;
  sun_ = new_sun;
  // The annotation inputs this consumer holds that NeedsRebuild does NOT cover (the sun and the
  // four grid-line lists), so this is where a change in any of them has to be noticed. No-ops
  // when nothing moved.
  RebuildAngularDistMasks();
  RebuildViewDistMasks();
  RebuildGridMasks();
  RebuildHorizonAnnotation();
  // AND the markers, which the zenith/nadir pair this generalizes did NOT need here. Those two are
  // pure geometry and every layout field they depend on is pinned for the consumer's life; four of
  // the six ids are defined relative to sun_, and sun_ is one of the two things this function
  // exists to change. Leaving it out would leave the sun-relative markers pointing at wherever the
  // sun was when the consumer was built.
  RebuildMarkerPoints();
  Reset();
}

// The marker id space is declared twice — as core's annotation::MarkerId and as this config
// layer's MarkerRefId — because config/ cannot include core/annotation_overlay.hpp (that header
// already includes config/render_config.hpp to take a RenderConfig, so the dependency would
// close a cycle). This translation unit is the only place the two meet, so the equality that makes
// the cast below sound is asserted right here rather than described in a comment somewhere:
// reordering either side, or adding an id to one of them alone, becomes a compile error instead of
// a marker that silently resolves to the wrong direction. Same shape as c_api_render.cpp's assertions for
// the OTHER pairing of this id space, MarkerId against LUMICE_ANNOTATION_MARKER_*.
static_assert(static_cast<int>(MarkerRefId::kZenith) == static_cast<int>(annotation::kMarkerZenith),
              "MarkerRefId and annotation::MarkerId have diverged");
static_assert(static_cast<int>(MarkerRefId::kNadir) == static_cast<int>(annotation::kMarkerNadir),
              "MarkerRefId and annotation::MarkerId have diverged");
static_assert(static_cast<int>(MarkerRefId::kSun) == static_cast<int>(annotation::kMarkerSun),
              "MarkerRefId and annotation::MarkerId have diverged");
static_assert(static_cast<int>(MarkerRefId::kSubsun) == static_cast<int>(annotation::kMarkerSubsun),
              "MarkerRefId and annotation::MarkerId have diverged");
static_assert(static_cast<int>(MarkerRefId::kAnthelion) == static_cast<int>(annotation::kMarkerAnthelion),
              "MarkerRefId and annotation::MarkerId have diverged");
static_assert(static_cast<int>(MarkerRefId::kAntisolar) == static_cast<int>(annotation::kMarkerAntisolar),
              "MarkerRefId and annotation::MarkerId have diverged");

void RenderConsumer::RebuildMarkerPoints() {
  annotation::Request req = MakeMaskRequest(config_);
  // The sun, which four of the six ids are reflections of. ComputeOverlay resolves each id against
  // this vector through core's own direction table (ResolveMarkerDir), so the two poles ignore it
  // and the other four do not — this file does not reproduce any of that arithmetic.
  float sun_dir[3];
  annotation::SunWorldDir(sun_, sun_dir);
  std::copy(std::begin(sun_dir), std::end(sun_dir), std::begin(req.reference_dir));

  // Every id, in canonical order, so overlay.markers[i] IS marker_points_[i] and no index map is
  // needed anywhere downstream.
  req.markers.reserve(annotation::kMarkerCount);
  for (int i = 0; i < annotation::kMarkerCount; ++i) {
    req.markers.push_back(static_cast<annotation::MarkerId>(i));
  }

  const annotation::Overlay overlay = annotation::ComputeOverlay(req, thread_budget_);
  // Defensive on the size: a degenerate view returns an empty overlay, and the table must then be
  // all-invalid rather than half-written.
  if (overlay.markers.size() != marker_points_.size()) {
    marker_points_.fill(annotation::CanvasPoint{});
    return;
  }
  std::copy(overlay.markers.begin(), overlay.markers.end(), marker_points_.begin());
}

void RenderConsumer::RebuildAngularDistMasks() {
  const auto& lines = config_.angular_dist_grid_;
  float sun_dir[3];
  annotation::SunWorldDir(sun_, sun_dir);

  std::vector<float> angles;
  angles.reserve(lines.size());
  for (const auto& line : lines) {
    angles.push_back(line.value_);
  }

  // The label switch joins the angle list and the sun in the change detector, because it is an
  // appearance field: it can flip under a reused consumer with the geometry untouched, and a
  // detector that watched only the geometry would keep the previous (empty) anchor list exactly
  // when the user has just asked for the text.
  const bool want_labels = config_.angular_dist_label_;
  if (angular_dist_masks_built_ && angles == angular_dist_mask_angles_ &&
      want_labels == angular_dist_labels_built_for_ &&
      std::equal(std::begin(sun_dir), std::end(sun_dir), std::begin(angular_dist_mask_sun_))) {
    return;
  }
  angular_dist_mask_angles_ = angles;
  std::copy(std::begin(sun_dir), std::end(sun_dir), std::begin(angular_dist_mask_sun_));
  angular_dist_masks_built_ = true;
  angular_dist_labels_built_for_ = want_labels;
  angular_dist_masks_.clear();
  angular_dist_far_masks_.clear();
  angular_dist_labels_.clear();
  if (angles.empty()) {
    return;
  }

  // ONE ComputeOverlay CALL PER LINE, deliberately, even though the API accepts the whole list at
  // once: a single call returns one union mask for the whole category, which cannot say which line
  // a lit pixel belongs to — and each line carries its own opacity_ and color_. Batching would be
  // correct only for a list whose entries all share an appearance, and adding that special case
  // buys a fast path for a shape nothing produces today. The cost is bounded and paid once per
  // config change, not per frame: at most LUMICE_MAX_CONFIG_GRID_LINES sweeps of W*H.
  annotation::Request req = MakeMaskRequest(config_);
  std::copy(std::begin(sun_dir), std::end(sun_dir), std::begin(req.reference_dir));

  // Anchors ride along on the SAME per-line call the mask already costs; the curve walk is the
  // increment, not a second sweep. Off when this family's switch is off, so a caller that draws no
  // circle text pays nothing for it.
  req.labels = want_labels;

  angular_dist_masks_.reserve(angles.size());
  for (size_t k = 0; k < angles.size(); ++k) {
    req.angular_dist_deg = { angles[k] };
    annotation::Overlay overlay = annotation::ComputeOverlay(req, thread_budget_);
    angular_dist_masks_.push_back(std::move(overlay.angular_dist));
    angular_dist_far_masks_.push_back(std::move(overlay.far_side.angular_dist));
    AppendLabels(overlay.labels, static_cast<int>(k), angular_dist_labels_);
  }
}

void RenderConsumer::RebuildViewDistMasks() {
  const auto& lines = config_.view_dist_grid_;
  std::vector<float> angles;
  angles.reserve(lines.size());
  for (const auto& line : lines) {
    angles.push_back(line.value_);
  }

  // Angle list and label switch only — no sun term, and no direction term at all. The centre is
  // the camera forward, which core derives from the view fields MakeMaskRequest copies in, and the
  // view is a NeedsRebuild field: a consumer that sees a different view is a different consumer.
  // So unlike RebuildAngularDistMasks above there is nothing here that can move under ResetWith
  // except the two appearance inputs compared below.
  const bool want_labels = config_.view_dist_label_;
  if (view_dist_masks_built_ && angles == view_dist_mask_angles_ && want_labels == view_dist_labels_built_for_) {
    return;
  }
  view_dist_mask_angles_ = angles;
  view_dist_masks_built_ = true;
  view_dist_labels_built_for_ = want_labels;
  view_dist_masks_.clear();
  view_dist_far_masks_.clear();
  view_dist_labels_.clear();
  if (angles.empty()) {
    return;
  }

  // One ComputeOverlay call per line, for the reason spelled out in RebuildAngularDistMasks: each
  // entry has its own appearance, and a union mask cannot say which line lit a pixel.
  annotation::Request req = MakeMaskRequest(config_);
  req.labels = want_labels;
  view_dist_masks_.reserve(angles.size());
  for (size_t k = 0; k < angles.size(); ++k) {
    req.view_dist_deg = { angles[k] };
    annotation::Overlay overlay = annotation::ComputeOverlay(req, thread_budget_);
    view_dist_masks_.push_back(std::move(overlay.view_dist));
    view_dist_far_masks_.push_back(std::move(overlay.far_side.view_dist));
    AppendLabels(overlay.labels, static_cast<int>(k), view_dist_labels_);
  }
}

void RenderConsumer::RebuildGridMasks() {
  RebuildLineFamilyMasks(LineFamily::kElevation);
  RebuildLineFamilyMasks(LineFamily::kLongitude);
}

void RenderConsumer::RebuildLineFamilyMasks(LineFamily family) {
  const bool is_elevation = family == LineFamily::kElevation;
  const auto& lines = is_elevation ? config_.elevation_grid_ : config_.longitude_grid_;
  auto& masks = is_elevation ? elevation_masks_ : longitude_masks_;
  auto& far_masks = is_elevation ? elevation_far_masks_ : longitude_far_masks_;
  auto& built_from = is_elevation ? elevation_mask_angles_ : longitude_mask_angles_;
  bool& built = is_elevation ? elevation_masks_built_ : longitude_masks_built_;
  auto& labels = is_elevation ? elevation_labels_ : longitude_labels_;
  bool& labels_built_for = is_elevation ? elevation_labels_built_for_ : longitude_labels_built_for_;
  // ONE switch for both families: the GUI has a single grid label control, and core's schema
  // follows it rather than inventing a distinction no consumer draws.
  const bool want_labels = config_.grid_label_;

  std::vector<float> angles;
  angles.reserve(lines.size());
  for (const auto& line : lines) {
    angles.push_back(line.value_);
  }

  // No sun term in this comparison, unlike RebuildAngularDistMasks: a parallel sits at a fixed
  // altitude and a meridian at a fixed azimuth, so neither curve moves when the sun does.
  // Same reason the angular-distance detector carries its switch: *_label_ is an appearance field
  // and can change with the angle list untouched.
  if (built && angles == built_from && want_labels == labels_built_for) {
    return;
  }
  built_from = angles;
  built = true;
  labels_built_for = want_labels;
  masks.clear();
  far_masks.clear();
  labels.clear();
  if (angles.empty()) {
    return;
  }

  // One ComputeOverlay call per line, for the reason spelled out in RebuildAngularDistMasks:
  // each entry carries its own opacity_ / color_, and a category-wide union mask cannot say which
  // line a lit pixel belongs to.
  annotation::Request req = MakeMaskRequest(config_);
  req.labels = want_labels;
  masks.reserve(angles.size());
  for (size_t k = 0; k < angles.size(); ++k) {
    if (is_elevation) {
      req.elevation_deg = { angles[k] };
    } else {
      req.longitude_deg = { angles[k] };
    }
    annotation::Overlay overlay = annotation::ComputeOverlay(req, thread_budget_);
    masks.push_back(std::move(is_elevation ? overlay.elevation : overlay.longitude));
    far_masks.push_back(std::move(is_elevation ? overlay.far_side.elevation : overlay.far_side.longitude));
    AppendLabels(overlay.labels, static_cast<int>(k), labels);
  }
}

// The horizon's line AND its label anchors, from ONE annotation::ComputeOverlay call — the same
// shape the three families above have, and the point of this task: the mask used to come from a
// second, independent path (BuildHorizonMask), so one curve was computed twice and the two
// computations were free to drift. Nothing else in the renderer decides where the line goes.
//
// `req.horizon` is unconditional, NOT gated on config_.horizon_: the mask's member declaration
// argues why (horizon_ is an appearance field that ResetWith can flip with no rebuild, so a mask
// built only for its construction-time value would be empty exactly when the user has just asked
// for the line). The LINE's own gate stays on config_.horizon_ alone, at the point of use in
// PostSnapshot; the TEXT's on config_.horizon_label_, here.
void RenderConsumer::RebuildHorizonAnnotation() {
  if (horizon_mask_built_ && config_.horizon_label_ == horizon_labels_built_for_) {
    return;  // nothing this depends on has moved (the view is fixed for a consumer's whole life)
  }
  horizon_mask_built_ = true;
  horizon_labels_built_for_ = config_.horizon_label_;
  horizon_labels_.clear();
  annotation::Request req = MakeMaskRequest(config_);
  req.horizon = true;
  // The curve walk is the only part the text switch can save, so it is the only part it gates.
  req.labels = config_.horizon_label_;
  annotation::Overlay overlay = annotation::ComputeOverlay(req, thread_budget_);
  horizon_mask_ = std::move(overlay.horizon);
  horizon_far_mask_ = std::move(overlay.far_side.horizon);
  globe_far_weight_ = std::move(overlay.far_side.weight);
  if (!config_.horizon_label_) {
    return;
  }
  // -1, not an index: the horizon has no line list to index into, which is also how PaintLabels
  // tells it apart from the three families that do (it is collected separately there).
  AppendLabels(overlay.labels, -1, horizon_labels_);
}

}  // namespace lumice
