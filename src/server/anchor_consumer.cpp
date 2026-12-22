#include "server/anchor_consumer.hpp"

#include <algorithm>
#include <cassert>

#include "core/anchor_buffer.hpp"
#include "core/color_util.hpp"
#include "core/lamp_transmission.hpp"
#include "util/logger.hpp"

namespace lumice {

namespace {
constexpr size_t kAnchorPixels = static_cast<size_t>(kAnchorWidth) * static_cast<size_t>(kAnchorHeight);
}  // namespace

AnchorConsumer::AnchorConsumer()
    : anchor_y_(std::make_unique<double[]>(kAnchorPixels)), proj_params_(BuildAnchorProjParams()) {
  std::fill_n(anchor_y_.get(), kAnchorPixels, 0.0);
}

void AnchorConsumer::Consume(const SimData& data) {
  // Mirrors RenderConsumer::Consume's own opening branch, and for the same reason: a
  // device-fused batch carries no host-side ray directions to project, only the plane the
  // device already accumulated. The two payload forms are mutually exclusive. The OUTER
  // per-renderer container is what is tested — "is this batch device-fused" is a property of
  // the batch, so no renderer index enters here; the plane this consumer then reads is the
  // session-level anchor_y_pixel_data_, not any renderer's.
  if (!data.xyz_pixel_data_.empty()) {
    AccumulateDevicePlane(data);
    return;
  }
  // The single-view lamp integral can be the only signal in this batch.
  if (!data.projected_.empty() && data.projected_.front().transmission_) {
    for (const auto& [pixel, y] : data.projected_.front().transmission_->anchor_y)
      anchor_y_[pixel] += y;
  }
  // Legacy-CPU worker-side projection: the worker already projected every outgoing ray of
  // this batch into anchor-plane pixel space (Simulator::SimulateOneWavelength, the flat
  // anchor_projected_pixel_/_y_ sidecar) — skip AccumulateOutgoing's own per-ray
  // lm_proj::ProjectExitToPixel loop and accumulate straight from it. Session-level like the
  // plane itself, so no renderer index enters here either. Empty on every batch the worker did
  // not project (GPU exit-seam — already returned above — any legacy-CPU batch that carried no
  // renderer, and a batch whose rays all read Y == 0), and AccumulateOutgoing then does what it
  // always did; on the last of those it merely re-derives an empty result.
  if (!data.anchor_projected_pixel_.empty()) {
    double* plane = anchor_y_.get();
    const size_t n = data.anchor_projected_pixel_.size();
    assert(data.anchor_projected_y_.size() == n && "anchor sidecar pixel/y lists must be parallel");
    for (size_t i = 0; i < n; ++i) {
      plane[static_cast<size_t>(data.anchor_projected_pixel_[i])] += data.anchor_projected_y_[i];
    }
    return;
  }
  AccumulateOutgoing(data);
}

void AnchorConsumer::AccumulateOutgoing(const SimData& data) {
  const size_t count = data.outgoing_w_.size();
  if (count == 0) {
    // 0-exit accounting batch (every ray filtered) — nothing landed anywhere, including
    // here. Same no-op the render path takes.
    return;
  }
  const float* d = data.outgoing_d_.data();
  const float* w = data.outgoing_w_.data();
  // Per-ray wavelength when the producer supplies it, else the batch's own. Same rule and
  // same precedence as RenderConsumer, so the anchor's Y is a strict slice of the Y the
  // renderers accumulate rather than a second, differently-clipped spectrum.
  const bool per_ray_wl = !data.outgoing_wl_.empty();
  const float* wl_buf = per_ray_wl ? data.outgoing_wl_.data() : nullptr;

  double* plane = anchor_y_.get();
  for (size_t i = 0; i < count; ++i) {
    const auto hit = lm_proj::ProjectExitToPixel(proj_params_, d[i * 3 + 0], d[i * 3 + 1], d[i * 3 + 2]);
    const float wl = per_ray_wl ? wl_buf[i] : data.curr_wl_;
    const float y = SpectrumToYSingle(wl, w[i]);
    if (y == 0.0f) {
      continue;
    }
    for (int k = 0; k < hit.count; ++k) {
      const int px = hit.hits[k].px;
      const int py = hit.hits[k].py;
      if (px < 0 || px >= kAnchorWidth || py < 0 || py >= kAnchorHeight) {
        continue;
      }
      plane[static_cast<size_t>(py) * static_cast<size_t>(kAnchorWidth) + static_cast<size_t>(px)] += y;
    }
  }
}

void AnchorConsumer::AccumulateDevicePlane(const SimData& data) {
  if (data.anchor_y_pixel_data_.size() != kAnchorPixels) {
    // Either the backend does not accumulate an anchor plane, or it disagrees with this
    // build about the anchor's geometry. Both are silent-wrong-number risks, but neither
    // is recoverable here and neither can be diagnosed from a per-batch log line that
    // would then fire thousands of times; the cross-backend agreement test is what fails
    // loudly. Leaving the plane untouched keeps the scalar at 0, which reads as "no
    // anchor" rather than as a plausible wrong value.
    //
    // Reported ONCE per consumer, then counted. The per-batch objection above is to the
    // volume, not to the signal: that agreement test is `-m slow` and no CI job runs it,
    // so before this line the only place the defect could show was a developer's machine
    // on the day they happened to run the slow leg. One line on the first batch puts it
    // in every log of every affected run; the counter says how many batches it swallowed.
    if (device_plane_size_mismatch_count_++ == 0) {
      ILOG_ERROR(logger_,
                 "device anchor plane has {} floats, expected {} ({}x{}); ignoring it for the whole run — "
                 "L99_sky will read 0, so ExposureScale() returns 0 and every ev_mode=relative render is black",
                 data.anchor_y_pixel_data_.size(), kAnchorPixels, kAnchorWidth, kAnchorHeight);
    }
    return;
  }
  const float* src = data.anchor_y_pixel_data_.data();
  double* dst = anchor_y_.get();
  // The plane is one drain window's fp32 atomics, bounded by the window; the fold is the
  // chain that grows with the run, so it lands in the double plane like every other add
  // into it. (This used to argue that a float sum was enough here because the error is
  // "sqrt(n) * eps" — the error of a constant addend against a large sum is not a random
  // walk, it is a bias, and the same argument had already been wrong once on the render
  // plane.)
  for (size_t p = 0; p < kAnchorPixels; ++p) {
    dst[p] += src[p];
  }
}

void AnchorConsumer::PrepareSnapshot() {
  snapshot_l99_sky_ = AnchorL99Sky(anchor_y_.get());
}

void AnchorConsumer::Reset() {
  std::fill_n(anchor_y_.get(), kAnchorPixels, 0.0);
  snapshot_l99_sky_ = 0.0f;
  // A reused consumer starts a new run, and the route (hence the backend that fills the
  // plane) can differ from the last one: "once" means once per run, not once per object.
  device_plane_size_mismatch_count_ = 0;
}

}  // namespace lumice
