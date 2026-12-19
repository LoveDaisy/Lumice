#include "presenter/engine_scene_bridge.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "presenter/aspect_ratio_rules.hpp"
#include "presenter/axis_presets.hpp"
#include "presenter/client_logger.hpp"
#include "presenter/color_class_presenter.hpp"
#include "presenter/document_json.hpp"
#include "presenter/document_semantics.hpp"
#include "presenter/engine_scene_bridge.hpp"
#include "presenter/filter_text.hpp"
#include "presenter/project_codec.hpp"
#include "util/color_space.hpp"
#include "util/lens_focal.hpp"
#include "util/lens_fov_default.hpp"
#include "util/path_utils.hpp"
namespace lumice::gui {
using json = nlohmann::json;
float ComputeGridStep(float fov) {
  // FOV here is full-angle in degrees (matches RenderConfig::fov / ViewProjection::fov).
  // Aim: ~4–6 grid lines across the visible FOV; round to a "nice" step.
  if (fov >= 120.0f)
    return 30.0f;
  if (fov >= 60.0f)
    return 20.0f;
  if (fov >= 30.0f)
    return 10.0f;
  if (fov >= 15.0f)
    return 5.0f;
  if (fov >= 6.0f)
    return 2.0f;
  if (fov >= 2.0f)
    return 1.0f;
  return 0.5f;
}

namespace {

// The shared body of the two expansions below: the angles g*step for g over an index range, with
// the g == 0 curve optionally left out. Written once because the two families differ only in that
// range and that flag — a second hand-rolled loop is a second place for the range to drift.
std::vector<float> GridAnglesOverIndexRange(float step, int index_lo, int index_hi, bool skip_zero) {
  std::vector<float> out;
  if (index_hi < index_lo) {
    return out;
  }
  out.reserve(static_cast<size_t>(index_hi - index_lo + 1));
  for (int g = index_lo; g <= index_hi; ++g) {
    if (skip_zero && g == 0) {
      continue;
    }
    out.push_back(static_cast<float>(g) * step);
  }
  return out;
}

}  // namespace

std::vector<float> ComputeGridElevationAngles(float step) {
  // ±80°, 0° excluded: the horizon owns that curve and carries its own colour.
  const int g_max = static_cast<int>(std::round(80.0f / step));
  return GridAnglesOverIndexRange(step, -g_max, g_max, /*skip_zero=*/true);
}

std::vector<float> ComputeGridLongitudeAngles(float step) {
  // (-180°, 180°]: starting one index above -g_max is what keeps the anti-meridian from being
  // emitted twice, once as -180° and once as +180°.
  const int g_max = static_cast<int>(std::round(180.0f / step));
  return GridAnglesOverIndexRange(step, -g_max + 1, g_max, /*skip_zero=*/false);
}
// Parse an EntryExit face-number text buffer to int. Empty / non-numeric
// text returns 0 (the OK-button gate stops invalid commits before reaching
// here; this fallback only ever runs for bypass paths like Immediate-mode
// half-typed input). Delegates to ValidateFaceNumberText for the syntax
// rules so the digit-cap and separator policy stay in lockstep with
// raypath_validation.cpp::kMaxFaceDigits — kind-specific legality
// (Prism vs Pyramid) is intentionally bypassed here because the GUI
// layer doesn't carry the kind context across to the serializer; the
// OK gate is the kind-aware authority.
static int ParseFaceNumberOrZero(const std::string& text) {
  if (text.empty()) {
    return 0;
  }
  // ValidateFaceNumberText with kPyramid covers the union of legal
  // faces — any text the syntax stage rejects (separators, non-digits,
  // overlong) bails to 0; only the kind-specific stage might "reject"
  // a legal-on-pyramid face we want to keep, which we tolerate here.
  const auto v = GuiValidateFaceNumberText(text, LUMICE_CRYSTAL_PYRAMID);
  if (v.state == LUMICE_RAYPATH_INVALID && v.message.find("not legal on this crystal type") == std::string::npos) {
    return 0;
  }
  // Safe to parse: ValidateFaceNumberText caps digit count.
  int value = 0;
  for (char c : text) {
    if (c < '0' || c > '9') {
      return 0;
    }
    value = value * 10 + (c - '0');
  }
  return value;
}

// Sentinel returned by ParseFaceNumberList for the wildcard (empty input).
static constexpr int kEEWildcardSentinel = -1;

// Local mirror of lumice::kMaxHits (src/core/def.hpp). Hardcoded here to keep
// the AGENTS.md "src/gui must not include core/ headers directly" boundary
// intact. Keep in sync if core/def.hpp::kMaxHits changes.


// Parse a comma-separated face-number list (EE multi-value OR input). Empty
// text returns a single-element list with the wildcard sentinel, so callers
// can uniformly take the cartesian product. Tokens are individually parsed
// via ParseFaceNumberOrZero; malformed tokens fall through to 0 there (the
// OK-button gate stops invalid commits before this is reached in normal
// use). Trailing comma is ignored — kIncomplete inputs should already have
// been rejected upstream.
static std::vector<int> ParseFaceNumberList(const std::string& text) {
  std::vector<int> out;
  if (text.empty()) {
    out.push_back(kEEWildcardSentinel);
    return out;
  }
  size_t pos = 0;
  while (pos < text.size()) {
    size_t end = text.find(',', pos);
    if (end == std::string::npos) {
      end = text.size();
    }
    if (end != pos) {
      out.push_back(ParseFaceNumberOrZero(text.substr(pos, end - pos)));
    }
    pos = end + 1;
  }
  if (out.empty()) {
    out.push_back(kEEWildcardSentinel);
  }
  return out;
}

// Decode the GUI length-mode trio into the core (min_len, max_len) pair.
// Mirrors the EntryExitParams docstring; see plan §3.3.
struct EELenBounds {
  int min_len;
  // -1 here means "no upper bound" (corresponds to std::optional<size_t> nullopt
  // on the core EntryExitFilterParam::max_len_). Distinct from
  // kEEWildcardSentinel which is the face-wildcard marker — same magic value,
  // different namespace: this one is never confused with a face id because
  // EELenBounds::max_len is only ever fed to a LUMICE_FilterParam.ee_max_len / parsed back
  // from min/max length JSON fields, not into the entry/exit face channels.
  int max_len;
};
static EELenBounds DecodeLengthMode(int mode, int min_len, int max_len) {
  switch (mode) {
    case 1:  // strict N
      return { std::max(min_len, 1), std::max(min_len, 1) };
    case 2:  // at most N
      return { 1, std::max(max_len, 1) };
    case 3:  // range [N,M]
      return { std::max(min_len, 1), std::max(max_len, std::max(min_len, 1)) };
    case 0:
    default:
      return { 1, -1 };
  }
}

// Clamp a GUI int to the C API ID range and warn on overflow.
static int ClampIdValue(int v, const char* field_name) {
  if (v < 0) {
    GUI_LOG_WARNING("[Filter] {} = {} clamped to 0 (LUMICE_MAX_ID range [0, {}])", field_name, v, LUMICE_MAX_ID);
    return 0;
  }
  constexpr int max_id = LUMICE_MAX_ID;
  if (v > max_id) {
    GUI_LOG_WARNING("[Filter] {} = {} clamped to {} (LUMICE_MAX_ID range [0, {}])", field_name, v, max_id, max_id);
    return max_id;
  }
  return v;
}

// ========== Unified sum-of-products expansion (single SYNC source) ==========
//
// Backend-agnostic intermediate representation of a GUI FilterConfig fully
// expanded to disjunctive normal form: an OR of clauses, each clause an AND of
// simple-filter term descriptors. ExpandFilterToScene is now its ONLY consumer —
// the historical second consumer (a hand-written JSON emit twin) is gone: JSON is
// produced by serializing the very LUMICE_Scene the commit path builds, so the two
// cannot drift by construction. (The prior arrangement — two hand-written expansion loops,
// one per output format — produced three separate correctness bugs before being unified.)
struct SimpleTermDesc {
  bool is_raypath = true;
  std::vector<int> raypath;         // valid when is_raypath (empty == match-all)
  int entry = kEEWildcardSentinel;  // valid when !is_raypath
  int exit = kEEWildcardSentinel;   // valid when !is_raypath
  int min_len = 1;                  // decoded EE length bounds (see EELenBounds)
  int max_len = -1;                 // -1 == unbounded
};
struct ExpandedFilter {
  std::vector<std::vector<SimpleTermDesc>> clauses;  // OR of (AND of terms)
  bool overflow = false;                             // set when expansion would exceed ABI clause/term caps
};

// Step A — one Factor → its OR-of-alternatives simple-term list (length >= 1).
// Reuses the existing type-internal multi-value atoms (ParseRaypathTextMultiSegment
// for ';' OR; ParseFaceNumberList + DecodeLengthMode for EE comma OR).
static std::vector<SimpleTermDesc> FactorAlternatives(const Factor& factor) {
  std::vector<SimpleTermDesc> alts;
  std::visit(
      [&](const auto& p) {
        using T = std::decay_t<decltype(p)>;
        if constexpr (std::is_same_v<T, RaypathParams>) {
          auto segs = ParseRaypathTextMultiSegment(p.raypath_text);
          if (segs.empty()) {
            // Empty text == match-all raypath: a single alternative, empty seq.
            alts.emplace_back();
          } else {
            for (auto& seg : segs) {
              SimpleTermDesc d;
              d.is_raypath = true;
              d.raypath = std::move(seg);
              alts.push_back(std::move(d));
            }
          }
        } else if constexpr (std::is_same_v<T, EntryExitParams>) {
          auto entries = ParseFaceNumberList(p.entry_text);
          auto exits = ParseFaceNumberList(p.exit_text);
          const auto bounds = DecodeLengthMode(p.length_mode, p.min_len, p.max_len);
          for (int e : entries) {
            for (int x : exits) {
              SimpleTermDesc d;
              d.is_raypath = false;
              d.entry = e;
              d.exit = x;
              d.min_len = bounds.min_len;
              d.max_len = bounds.max_len;
              alts.push_back(d);
            }
          }
        }
      },
      factor);
  return alts;
}

// Declared in raypath_segments.hpp — shared single-alternative gate consumed by
// color_window.cpp so its front-end pre-checks can never drift from FillColorPredicate below.
int CountFactorAlternatives(const Factor& factor) {
  return static_cast<int>(FactorAlternatives(factor).size());
}

std::vector<int> FactorFaceNumbers(const Factor& factor) {
  std::vector<int> faces;
  for (const auto& alt : FactorAlternatives(factor)) {
    if (alt.is_raypath) {
      faces.insert(faces.end(), alt.raypath.begin(), alt.raypath.end());
    } else {
      for (int f : { alt.entry, alt.exit }) {
        if (f != kEEWildcardSentinel) {
          faces.push_back(f);
        }
      }
    }
  }
  std::sort(faces.begin(), faces.end());
  faces.erase(std::unique(faces.begin(), faces.end()), faces.end());
  return faces;
}

// Steps A–C — GUI FilterConfig → OR of AND-clauses. A summand (AND-of-factors)
// distributes over each factor's internal OR via a Cartesian product (DNF):
// AND(EE{3,4}, RP) = OR(AND(EE3,RP), AND(EE4,RP)). Concatenating every summand's
// clauses gives the full clause set. THIS is the single expansion source.
static ExpandedFilter ExpandSopToClauses(const FilterConfig& f) {
  ExpandedFilter ef;
  const size_t kMaxClauses = static_cast<size_t>(LUMICE_MAX_CONFIG_CLAUSES);
  const size_t kMaxTerms = static_cast<size_t>(LUMICE_MAX_CONFIG_TERMS);
  const bool solo = HasFilterSolo(f.param);
  for (const auto& summand : f.param) {
    if (!summand.Active(solo)) {
      // A factor-less row (blank / all-whitespace summand text) states no predicate, so it
      // states nothing — and nothing is not "everything". It used to lower to one clause
      // holding a single match-all term, which under filter_in widens the whole OR to
      // everything (the user's other rows stop meaning anything) and under filter_out
      // excludes every ray (a black render, with nothing on screen saying why).
      // edit_modals.cpp's commit path already reads a blank row this way — it strips blank
      // rows before building the filter — so this is the load/expand side catching up to the
      // editor rather than a new rule.
      //
      // Among selected rows this drops only rows without factors. A row holding one factor whose
      // text is empty is a different shape and a different statement — it is the editor's
      // match-all, it reaches FactorAlternatives' empty-text branch, and make_term commits it
      // as core's `none`. Both core decoders build that shape for the two spellings core reads
      // as match-all (an absent `type`, and `"type": "none"`); an explicitly empty `raypath`
      // array is NOT one of them — core matches no ray at all with it, and both decoders
      // refuse it out loud rather than build a row here that would mean its opposite.
      // The two intents are separated by shape, and this branch is the only place the
      // separation is enforced — widening the condition would silently delete the wildcard.
      continue;
    }
    // Multi-factor AND rows produce multi-term clauses; cap term count per clause.
    if (summand.factors.size() > kMaxTerms) {
      ef.overflow = true;
      break;
    }
    // Cartesian product across the summand's factors. Per-factor alternative
    // counts are individually bounded (facelist / raypath-segment sizes), but the
    // cross-factor product (the AND-chain) is exponential — so cap the RUNNING
    // product BEFORE materializing each level, and cap the total across summands,
    // against the ABI clause limit. A crafted .lmc summands row (not input-box
    // limited) can otherwise force unbounded materialization (allocation audit
    // Major 2 / plan R4). On overflow, both emit twins degrade gracefully.
    std::vector<std::vector<SimpleTermDesc>> acc{ {} };  // seed with one empty clause
    for (const auto& factor : summand.factors) {
      auto alts = FactorAlternatives(factor);
      const size_t alt_n = alts.empty() ? 1 : alts.size();
      if (ef.clauses.size() + acc.size() * alt_n > kMaxClauses) {
        ef.overflow = true;
        break;
      }
      std::vector<std::vector<SimpleTermDesc>> next;
      next.reserve(acc.size() * alt_n);
      for (const auto& clause : acc) {
        for (const auto& alt : alts) {
          auto extended = clause;
          extended.push_back(alt);
          next.push_back(std::move(extended));
        }
      }
      acc = std::move(next);
    }
    if (ef.overflow) {
      break;
    }
    for (auto& clause : acc) {
      ef.clauses.push_back(std::move(clause));
    }
  }
  if (ef.overflow) {
    // Bounded degenerate stand-in so downstream never sees a huge tree; both
    // emit twins detect ef.overflow and handle it (struct drops, JSON warns).
    ef.clauses.clear();
    ef.clauses.push_back(std::vector<SimpleTermDesc>{ SimpleTermDesc{} });
    return ef;
  }
  // Zero clauses is now a legitimate result, not a state to defend against: it is what a filter
  // whose every row was blank expands to, and it means the filter says nothing — i.e. there is no
  // filter. This used to insert a match-all clause here, which turned "says nothing" into "matches
  // everything", the same inversion the factor-less branch above used to make one row at a time.
  // ExpandFilterToScene reads the empty clause set as FilterExpansionOutcome::kNoFilter and the
  // entry commits with no filter attached.
  return ef;
}

// Live SoP expansion — see file_io.hpp. Cheap on-typing
// summary that delegates to ExpandSopToClauses so the live preview and the
// commit path share the same expansion arithmetic (no drift). Only the total
// clause count + overflow flag are exposed; the callers do not need to see the
// clause contents.
SopExpansionSummary SummarizeSopExpansion(const FilterConfig& f) {
  const ExpandedFilter ef = ExpandSopToClauses(f);
  SopExpansionSummary summary;
  summary.clause_count = ef.clauses.size();
  summary.overflow = ef.overflow;
  return summary;
}

// True when the expansion collapses to a single simple filter (1 clause, 1 term):
// single raypath / single EE / single-factor single-alternative row. Such filters
// emit ONE simple filter with no wrapping complex (byte-equivalent to pre-uplift).
//
// ⚠️ NOT the same as gui_state.hpp's IsDegenerateSingleFactor (degeneracy distinction):
// this operates on the POST-Cartesian ExpandedFilter (clause/term level); that operates
// on the FilterConfig SoP (row/factor level). They are NOT equivalent — e.g. a single-row
// single-factor raypath with ';' multi-segments is IsDegenerateSingleFactor()==true but
// expands to multiple clauses (IsDegenerateSingleTerm()==false). Do not assume they sync.
static bool IsDegenerateSingleTerm(const ExpandedFilter& ef) {
  return ef.clauses.size() == 1 && ef.clauses[0].size() == 1;
}

// ========== Core Config Serialization (export path) ==========

bool BuildExportJsonOrWarn(const SceneDocument& state, std::string* out_json, std::string* out_warning) {
  // ONE scene serves both roles the pre-handle code needed two constructions for: it is the
  // overflow-validation object AND the export source. (The old code built a throwaway
  // LUMICE_Config `probe` purely to reuse the commit path's ABI-bounds check, then discarded it
  // and re-emitted the same config through a separately-maintained ~180-line JSON writer.)
  // Export and simulation therefore reject an over-limit filter identically by construction, not
  // by two implementations agreeing — the latter previously let export silently write a
  // semantically-opposite match-all stand-in for a filter the simulator refused.
  // The front-hemisphere clip USED to be refused here: it was a GUI-only shader crop
  // (preview_renderer.cpp's u_front) with no field on the far side, and both alternatives to
  // refusing were worse (encoding "visible": "front" hits NLOHMANN_JSON_SERIALIZE_ENUM's
  // unregistered-string-maps-to-the-first-entry rule and would silently render the UPPER
  // hemisphere; dropping it would export a picture wider than the one on screen). It is now a real
  // core field — RenderConfig::front_ / LUMICE_RenderParam::front, its own top-level "front" JSON
  // key rather than a fourth `visible` enumerator — so BuildScene's export arm writes it and the
  // CLI reproduces the clip. No rejection remains.
  //
  // Every rejection below shares the single *out_warning string: if a document trips more than
  // one, only the first is shown (first-match-wins by check order, not by severity). That is
  // still sound because all three remaining rejections are BuildScene's own single-failure funnel
  // — the first one hit returns immediately and the other two structs are therefore never filled,
  // so at most one can be set. Reconsider if a rejection is ever added that is decidable OUTSIDE
  // BuildScene, since that would reintroduce the possibility of two true at once.
  FilterOverflowInfo overflow;
  ColorClassOverflowInfo color_overflow;
  GridOverflowInfo grid_overflow;
  ScenePtr scene = BuildScene(state, SceneIntent::kJsonExport, &overflow, &color_overflow, &grid_overflow);
  if (!scene) {
    if (out_warning) {
      // Each branch names the resource it is about. The three overflow structs are disjoint by
      // construction — BuildScene fills at most one and returns immediately — so the order here
      // reports which check actually fired, not which is listed first.
      // color_overflow.class_index >= 0 iff BuildScene failed on the color-class walk
      // (which runs strictly after the filter walk) rather than a physical-filter overflow —
      // reusing the filter-overflow wording here would misattribute the resource and the
      // limit number (allocation audit Major 1).
      if (grid_overflow.family != GridOverflowInfo::Family::kNone) {
        const bool elevation = grid_overflow.family == GridOverflowInfo::Family::kElevation;
        *out_warning = std::string("The coordinate grid needs ") + std::to_string(grid_overflow.count) + " " +
                       (elevation ? "elevation" : "longitude") + " lines at this field of view, over the export " +
                       "limit of " + std::to_string(LUMICE_MAX_CONFIG_GRID_LINES) +
                       ".\nNo config was exported. Widen the field of view, or turn the Grid lines off in the "
                       "Display group, and try again.";
      } else if (color_overflow.class_index >= 0) {
        *out_warning = "This raypath color configuration exceeds its limits (" +
                       FormatColorOverflowLocator(color_overflow) +
                       ").\nNo config was exported. Simplify the color configuration and try again.";
      } else {
        const std::string locator = FormatOverflowLocator(overflow);
        *out_warning = "This filter has too many OR segments / values to export (limit " +
                       std::to_string(LUMICE_MAX_CONFIG_CLAUSES) + "; " + locator +
                       ").\nNo config was exported. Simplify the filter and try again.";
      }
    }
    return false;
  }
  if (out_json || state.exclusive_colors) {
    // LUMICE_SceneToJson emits compact JSON (root.dump()); the exported file is read and edited
    // by humans and fed to the CLI, so restore the 2-space indentation the GUI has always
    // written. Re-indenting here (rather than widening the C API with a pretty-print flag) keeps
    // the formatting choice where the audience is.
    size_t len = 0;
    if (LUMICE_SceneToJson(scene.get(), nullptr, 0, &len) != LUMICE_OK) {
      GUI_LOG_WARNING("[FileIO] BuildExportJsonOrWarn: LUMICE_SceneToJson failed to size the document");
      return false;
    }
    std::string buf(len + 1, '\0');
    if (LUMICE_SceneToJson(scene.get(), buf.data(), buf.size(), nullptr) != LUMICE_OK) {
      GUI_LOG_WARNING("[FileIO] BuildExportJsonOrWarn: LUMICE_SceneToJson failed to serialize the scene");
      return false;
    }
    buf.resize(len);
    const auto root = json::parse(buf);
    // Export does not commit the scene. Apply the same wire binding gate as
    // project save before giving the caller anything it could write to disk.
    if (state.exclusive_colors && !ValidColorBindings(root.at("scene").at("scattering"), root.at("raypath_color"))) {
      GUI_LOG_WARNING("[FileIO] BuildExportJsonOrWarn: invalid exclusive Colors bindings");
      return false;
    }
    if (out_json)
      *out_json = root.dump(2);
  }
  return true;
}

// Forward decl: FillColorPredicate is the single source of truth for
// (ColorClassRefConfig → LUMICE_ColorPredicate) translation. Since the JSON emit is now
// produced by serializing the very same LUMICE_Scene the commit path builds, struct/JSON
// pixel-equivalence is structural — there is no second predicate emitter to keep in sync.
static bool FillColorPredicate(LUMICE_ColorPredicate* dst, const ColorClassRefConfig& ref);


// ========== Build a LUMICE_Scene handle (for LUMICE_CommitScene / LUMICE_SceneToJson) ==========

static void FillAxisDist(const AxisDist& src, LUMICE_Distribution* dst) {
  dst->type = AxisDistTypeToWire(src.type);
  dst->center = src.mean;
  dst->spread = src.std;
}

// Helper: fill a LUMICE_CrystalParam from GUI CrystalConfig.
// `dst->id` is deliberately NOT set: LUMICE_SceneAddCrystal ignores any incoming .id and
// assigns its own sequential id, returned via out_id (lumice_scene.h "Incremental build" contract).
// Field-sync guard: see the sizeof(CrystalConfig) static_assert near SerializeCrystal above —
// the number itself lives only there, never here. One copy guards both functions (same TU,
// identical condition); this comment keeps the pairing obvious to readers.
void FillCrystalParam(const CrystalConfig& c, LUMICE_CrystalParam* dst) {
  dst->type = c.type == CrystalType::kPrism ? 0 : 1;
  // GUI shape fields are now first-class ShapeDist; map each straight to LUMICE_Distribution so a
  // GUI-configured randomization actually reaches the simulator (the pre-upgrade NO_RANDOM wrapper
  // silently flattened every field). ToLumiceDistribution is a value-aligned static_cast.
  dst->height = ToLumiceDistribution(c.height);
  dst->prism_h = ToLumiceDistribution(c.prism_h);
  dst->upper_h = ToLumiceDistribution(c.upper_h);
  dst->lower_h = ToLumiceDistribution(c.lower_h);
  dst->upper_wedge_angle = c.upper_alpha;
  dst->lower_wedge_angle = c.lower_alpha;
  for (int i = 0; i < 6; i++) {
    dst->face_distance[i] = ToLumiceDistribution(c.face_distance[i]);
  }
  // Sync groups (v4.13). Same shared translation the preview path uses (crystal_preview.cpp's
  // BuildCrystalMeshData) — the two must agree or the preview shows a crystal the simulator never
  // traces. Raw values; core canonicalizes.
  FillSyncGroupArray(c, dst->sync_group);
  FillAxisDist(c.zenith, &dst->zenith);
  FillAxisDist(c.azimuth, &dst->azimuth);
  FillAxisDist(c.roll, &dst->roll);
}

// Expand a GUI FilterConfig into the scene: one simple filter, or (for a multi-clause /
// multi-term SoP) N simple filters + 1 complex filter whose composition references them by the
// ids the Scene handed back. Sets *out_main_id to the id a scattering entry should reference
// (the complex id when expanded, else the sole simple id). `filter_count` is the running number
// of filters already added to `scene`; it is read for the capacity pre-check and advanced here.
//
// On overflow / any Add failure this returns false and BuildScene destroys the whole scene, so
// there is no "no partial writes" contract to maintain any more (the pre-handle struct version
// had to check every bound up front because its output buffer was the caller's and survived a
// failed call; a partially-built Scene is simply never observable).
//
// The clause / term / filter-capacity pre-checks are kept even though LUMICE_SceneAdd* validates
// too, because only THIS side knows the GUI's (layer, entry, filter name) locator — the Scene can
// only report "this one call was rejected". The pre-handle `composition_count >=
// LUMICE_MAX_CONFIG_COMPLEX` check is gone: it guarded LUMICE_Config's fixed compositions[] pool,
// and a Scene stores each composition inline in its filter object, so that pool no longer exists.
// Complex filters stay bounded by LUMICE_MAX_CONFIG_FILTERS (each consumes >= 2 filter slots).
//
// Three outcomes, not two. "Attached" and "over the ABI bounds" were once the whole space, so a
// bool carried them; a filter whose every row is blank now expands to zero clauses, which is
// neither — it is a filter that says nothing, and the entry it belongs to commits with no filter.
// Spelling that as a third `bool` out-param would leave the two failure-ish results distinguishable
// only by reading both, and getting them backwards silently swaps "refuse the whole commit" for
// "drop the user's filter", so they are named instead.
enum class FilterExpansionOutcome {
  kAttached,  // the filter is in the scene; *out_main_id is what the entry should point at
  kNoFilter,  // the filter states nothing (every row blank) — attach nothing, commit proceeds
  kOverflow,  // exceeds ABI clause / term / filter caps — the caller must abandon the commit
};

static FilterExpansionOutcome ExpandFilterToScene(const FilterConfig& f, LUMICE_Scene* scene, int* filter_count,
                                                  int* out_main_id) {
  const int action = f.action;
  const int symmetry = (f.sym_p ? 1 : 0) | (f.sym_b ? 2 : 0) | (f.sym_d ? 4 : 0);
  // Build one term's LUMICE_FilterParam. `.id` is left zero on purpose — LUMICE_SceneAddFilter
  // ignores it and assigns the id it returns via out_id.
  auto make_term = [&](const SimpleTermDesc& t) {
    LUMICE_FilterParam dst{};
    dst.action = action;
    dst.symmetry = symmetry;
    if (t.is_raypath) {
      if (t.raypath.empty()) {
        // A term with no faces in it is the editor's match-all, and this is the one place that has
        // to be said in core's vocabulary. RAYPATH with raypath_count 0 is NOT how core says it:
        // from that core builds a raypath orbit whose canonical sequence has length zero, and
        // RaypathOrbit::Contains rejects on the length compare before it reads a byte, so the
        // filter matches nothing — the exact opposite of the row. Under filter_in that is the
        // difference between a picture and a black frame, with nothing on screen to say which
        // document produced it. NONE is core's own name for the filter that passes everything.
        //
        // FillColorPredicate below has read the identical input this way for a while; it writes
        // LUMICE_FILTER_TYPE_UNSET rather than NONE, and that is not a second opinion. lumice_scene.h
        // gives UNSET opposite meanings in the two structs — rejected at commit in a
        // LUMICE_FilterParam, match-all in a LUMICE_ColorPredicate — so the two spellings are the
        // same statement about what core will do.
        dst.type = LUMICE_FILTER_TYPE_NONE;
        return dst;
      }
      dst.type = LUMICE_FILTER_TYPE_RAYPATH;
      dst.raypath_count =
          static_cast<int>(std::min(t.raypath.size(), static_cast<size_t>(LUMICE_MAX_CONFIG_RAYPATH_LEN)));
      for (int k = 0; k < dst.raypath_count; k++) {
        dst.raypath[k] = t.raypath[k];
      }
    } else {
      dst.type = LUMICE_FILTER_TYPE_ENTRY_EXIT;
      dst.ee_entry = (t.entry == kEEWildcardSentinel) ? -1 : ClampIdValue(t.entry, "entry");
      dst.ee_exit = (t.exit == kEEWildcardSentinel) ? -1 : ClampIdValue(t.exit, "exit");
      dst.ee_min_len = t.min_len;
      dst.ee_max_len = t.max_len;
    }
    return dst;
  };

  const ExpandedFilter ef = ExpandSopToClauses(f);
  if (ef.overflow) {
    return FilterExpansionOutcome::kOverflow;  // exceeds ABI clause/term caps — graceful drop
  }
  if (ef.clauses.empty()) {
    // Every row was blank, so the filter states nothing. Checked before the overflow-shaped
    // returns below and kept distinct from them: this is not a rejection, and the caller must
    // commit the scene without a filter on this entry rather than abandon the commit.
    return FilterExpansionOutcome::kNoFilter;
  }

  if (IsDegenerateSingleTerm(ef)) {
    if (*filter_count >= LUMICE_MAX_CONFIG_FILTERS) {
      return FilterExpansionOutcome::kOverflow;
    }
    const LUMICE_FilterParam param = make_term(ef.clauses[0][0]);
    if (LUMICE_SceneAddFilter(scene, &param, out_main_id) != LUMICE_OK) {
      return FilterExpansionOutcome::kOverflow;
    }
    (*filter_count)++;
    return FilterExpansionOutcome::kAttached;
  }

  int total_terms = 0;
  for (const auto& clause : ef.clauses) {
    if (static_cast<int>(clause.size()) > LUMICE_MAX_CONFIG_TERMS) {
      // AND terms per clause (newly reachable via multi-factor rows)
      return FilterExpansionOutcome::kOverflow;
    }
    total_terms += static_cast<int>(clause.size());
  }
  if (static_cast<int>(ef.clauses.size()) > LUMICE_MAX_CONFIG_CLAUSES ||
      *filter_count + total_terms + 1 > LUMICE_MAX_CONFIG_FILTERS) {
    return FilterExpansionOutcome::kOverflow;
  }

  // Add the per-term simple filters first (clause order, term order within clause), collecting
  // the ids the Scene assigned. The composition then references THOSE ids rather than ids this
  // function predicts — the pre-handle version had to compute `next_filter_id + running` because
  // it owned the id space; the Scene owns it now (lumice_scene.h: "Cross-referencing fields the caller
  // constructs later ... MUST use these returned out_id values").
  const int clause_n = static_cast<int>(ef.clauses.size());
  std::vector<int> term_counts_vec;
  std::vector<int> term_ids_vec;
  term_counts_vec.reserve(static_cast<size_t>(clause_n));
  term_ids_vec.reserve(static_cast<size_t>(total_terms));
  for (const auto& clause : ef.clauses) {
    term_counts_vec.push_back(static_cast<int>(clause.size()));
    for (const auto& term : clause) {
      const LUMICE_FilterParam param = make_term(term);
      int term_id = -1;
      if (LUMICE_SceneAddFilter(scene, &param, &term_id) != LUMICE_OK) {
        return FilterExpansionOutcome::kOverflow;
      }
      (*filter_count)++;
      term_ids_vec.push_back(term_id);
    }
  }

  // Compose the (clause_count, term_counts, term_ids) triple, hand it to the Scene, release it
  // immediately: LUMICE_SceneAddComplexFilter deep-copies the composition before returning, so
  // it must not outlive this call (and leaks if never released).
  LUMICE_ComplexComposition comp{};
  if (LUMICE_CompositionSetClauses(&comp, clause_n, term_counts_vec.data(), term_ids_vec.data()) != LUMICE_OK) {
    return FilterExpansionOutcome::kOverflow;
  }
  LUMICE_FilterParam complex_param{};
  complex_param.action = action;
  complex_param.symmetry = symmetry;
  complex_param.type = LUMICE_FILTER_TYPE_COMPLEX;  // ignored by AddComplexFilter; set for clarity
  const LUMICE_ErrorCode err = LUMICE_SceneAddComplexFilter(scene, &complex_param, &comp, out_main_id);
  LUMICE_CompositionReleaseClauses(&comp);
  if (err != LUMICE_OK) {
    return FilterExpansionOutcome::kOverflow;
  }
  (*filter_count)++;
  return FilterExpansionOutcome::kAttached;
}

std::string FormatOverflowLocator(const FilterOverflowInfo& overflow) {
  // 1-based Layer/Entry to match the panel header convention (panels.cpp "Layer %d"). The `+ 1`
  // itself lives in DisplayLayerNumber / DisplayEntryNumber (scene_document.hpp) — this locator was one
  // of only two sites that got the base right while four others rendered the same indices 0-based.
  const std::string pos = "Layer " + std::to_string(DisplayLayerNumber(overflow.layer_index)) + " / Entry " +
                          std::to_string(DisplayEntryNumber(overflow.entry_index));
  if (!overflow.filter_name.empty()) {
    return "filter \"" + overflow.filter_name + "\", " + pos;
  }
  return pos;
}

std::string FormatColorOverflowLocator(const ColorClassOverflowInfo& overflow) {
  if (overflow.class_over_cap) {
    return "too many color classes (limit " + std::to_string(LUMICE_MAX_CONFIG_COLOR_CLASSES) + ")";
  }
  // 1-based class index to match the panel's user-facing numbering convention.
  return "color class " + std::to_string(overflow.class_index + 1) + " has too many match references (limit " +
         std::to_string(LUMICE_MAX_CONFIG_COLOR_REFS) + ")";
}

// Raypath color Step 3: fill a single LUMICE_ColorPredicate from a GUI ColorClassRefConfig.
// `match_all=true` (or empty/whitespace predicate_text) → LUMICE_FILTER_TYPE_UNSET.
// Non-empty text is parsed via raypath_segments::ParseSummandText; only single-Factor and
// single-alternative results are accepted (LUMICE_ColorPredicate is a single-atom carrier per
// Design 2). If the text does not resolve to exactly one atom, returns false — caller
// (AddColorClasses below) treats it as "skip this ref" (mirrors the plan §3 decision:
// arbitrary AND/multi-alt goes through combine:all across refs, not inside one predicate).
static bool FillColorPredicate(LUMICE_ColorPredicate* dst, const ColorClassRefConfig& ref) {
  *dst = LUMICE_ColorPredicate{};
  // Per-reference symmetry — symmetry bitmask (1=P, 2=B, 4=D). Applies uniformly to all
  // predicate types (UNSET/RAYPATH/ENTRY_EXIT) so it lives before the type
  // dispatch. Literal 1/2/4 mirrors src/server/scene_config_to_json.cpp SymmetryBitsToString
  // (no named LUMICE_SYM_* constants in the public header today); keep in sync.
  dst->symmetry = (ref.sym_p ? 1 : 0) | (ref.sym_b ? 2 : 0) | (ref.sym_d ? 4 : 0);
  const std::string trimmed = TrimRaypathSegment(ref.predicate_text);
  if (ref.match_all || trimmed.empty()) {
    dst->type = LUMICE_FILTER_TYPE_UNSET;  // match-all whole-crystal
    return true;
  }
  const auto factors = ParseSummandText(trimmed);
  if (factors.size() != 1) {
    return false;
  }
  const auto alts = FactorAlternatives(factors[0]);
  if (alts.size() != 1) {
    return false;
  }
  const SimpleTermDesc& t = alts[0];
  if (t.is_raypath) {
    if (t.raypath.empty()) {
      // Match-all raypath (whole-crystal via empty raypath) — represent as UNSET to align
      // with core RaypathColorRef default (no `type` field == NoneFilterParam == match-all).
      dst->type = LUMICE_FILTER_TYPE_UNSET;
      return true;
    }
    dst->type = LUMICE_FILTER_TYPE_RAYPATH;
    dst->raypath_count =
        static_cast<int>(std::min(t.raypath.size(), static_cast<size_t>(LUMICE_MAX_CONFIG_RAYPATH_LEN)));
    for (int k = 0; k < dst->raypath_count; k++) {
      dst->raypath[k] = t.raypath[k];
    }
    return true;
  }
  dst->type = LUMICE_FILTER_TYPE_ENTRY_EXIT;
  dst->ee_entry = (t.entry == kEEWildcardSentinel) ? -1 : ClampIdValue(t.entry, "entry");
  dst->ee_exit = (t.exit == kEEWildcardSentinel) ? -1 : ClampIdValue(t.exit, "exit");
  dst->ee_min_len = t.min_len;
  dst->ee_max_len = t.max_len;
  return true;
}

// Commit order binds live planes. Files instead store initial Painter order, never new creation IDs.
json ExclusiveColorsJson(const SceneDocument& state, bool display_order) {
  const char* modes[] = { "dominant", "additive", "painter" };
  json colors = { { "assignment", "exclusive" },
                  { "natural", state.natural_visible },
                  { "mode", modes[std::clamp(state.raypath_color_mode, 0, 2)] },
                  { "classes", json::array() } };
  const auto order = ColorClassDisplayOrder(state);
  for (size_t i = 0; i < order.size(); ++i) {
    const auto& cls = state.raypath_color[display_order ? order[i] : i];
    json rule = { { "created", cls.created },
                  { "color", { cls.color[0], cls.color[1], cls.color[2] } },
                  { "visible", cls.visible },
                  { "solo", cls.solo } };
    if (cls.population) {
      rule["population"] = cls.population;
    } else {
      rule["combine"] = cls.combine == kDocumentCombineDnf ? "dnf" : cls.combine == kDocumentCombineAll ? "all" : "any";
      rule["match"] = json::array();
      for (const auto& ref : cls.match) {
        json item = { { "population", ref.population } };
        if (ref.term)
          item["term"] = ref.term;
        std::string symmetry;
        if (ref.sym_p)
          symmetry += 'P';
        if (ref.sym_b)
          symmetry += 'B';
        if (ref.sym_d)
          symmetry += 'D';
        if (!symmetry.empty())
          item["symmetry"] = symmetry;
        LUMICE_ColorPredicate pred{};
        if (!FillColorPredicate(&pred, ref))
          return nullptr;
        if (pred.type == LUMICE_FILTER_TYPE_RAYPATH) {
          item["type"] = "raypath";
          item["raypath"] = std::vector<int>(pred.raypath, pred.raypath + pred.raypath_count);
        } else if (pred.type == LUMICE_FILTER_TYPE_ENTRY_EXIT) {
          item["type"] = "entry_exit";
          if (pred.ee_entry >= 0)
            item["entry"] = pred.ee_entry;
          if (pred.ee_exit >= 0)
            item["exit"] = pred.ee_exit;
          if (pred.ee_min_len > 1)
            item["min_len"] = pred.ee_min_len;
          if (pred.ee_max_len > 0)
            item["max_len"] = pred.ee_max_len;
        }
        rule["match"].push_back(std::move(item));
      }
    }
    colors["classes"].push_back(std::move(rule));
  }
  return colors;
}

// Walk state.raypath_color and add one LUMICE_ColorClass per class to
// `scene`. Returns false on ABI-bounds overflow (class count or per-class ref count over cap)
// and reports the offending index via `color_overflow` (when non-null). Orphan refs
// (crystal_pool_id not in `crystal_pool_to_core` because the referenced crystal isn't in any
// active scattering entry) are SKIPPED at the ref level (not the class) with a warning log —
// mirrors the plan §3 graceful degradation for referenced placements the user removed after
// configuring the color class. Bad predicate text (multi-factor / multi-alt) is likewise
// skipped at the ref level.
//
// The pre-handle version had to call LUMICE_ConfigCreateColorClasses first (LUMICE_Config's
// raypath_color is an owning heap array the caller then had to Release). LUMICE_SceneAddColorClass
// deep-copies a stack temporary instead, so that whole allocate-then-fill-in-place ownership
// dance is gone.
static bool AddColorClasses(const SceneDocument& state, const std::map<int, int>& crystal_pool_to_core,
                            LUMICE_Scene* scene, ColorClassOverflowInfo* color_overflow) {
  const int n_classes = static_cast<int>(state.raypath_color.size());
  if (n_classes > LUMICE_MAX_CONFIG_COLOR_CLASSES) {
    if (color_overflow != nullptr) {
      color_overflow->class_index = LUMICE_MAX_CONFIG_COLOR_CLASSES;
      color_overflow->ref_index = -1;
      color_overflow->class_over_cap = true;
    }
    return false;
  }
  // ABI-bounds pre-check on per-class ref counts (COUNTING orphan/invalid refs would be
  // wrong — those will be skipped; count only the surviving refs to compare with the cap).
  // Two-pass approach: first count surviving refs per class, reject any class over cap;
  // then emit. Rejecting BEFORE the first Add keeps the overflow report (which class, which
  // ref) exact — the Scene could only tell us "this Add was rejected".
  std::vector<std::vector<int>> keep_refs(n_classes);  // per-class list of surviving ref indices
  for (int i = 0; i < n_classes; i++) {
    const auto& cls = state.raypath_color[i];
    for (int j = 0; j < static_cast<int>(cls.match.size()); j++) {
      const auto& ref = cls.match[j];
      // Layer bound, mirroring the crystal check right below it. It was missing, and its absence
      // was the second half of the display/truth split the Colors window used to have: the row
      // showed a clamped in-range layer while `dref.layer = ref.layer_idx` handed the unclamped
      // one straight to the scene. The window now shows the stored value as broken; this is the
      // matching promise on the commit side, that a broken one is not quietly committed either.
      if (ref.layer_idx < 0 || static_cast<size_t>(ref.layer_idx) >= state.layers.size()) {
        GUI_LOG_WARNING("[FileIO] raypath_color[{}].match[{}] references layer {} which is not in the scene; skipped.",
                        i, j, ref.layer_idx);
        continue;
      }
      if (crystal_pool_to_core.find(ref.crystal_pool_id) == crystal_pool_to_core.end()) {
        GUI_LOG_WARNING(
            "[FileIO] raypath_color[{}].match[{}] references crystal pool {} not present in scene; skipped.", i, j,
            ref.crystal_pool_id);
        continue;
      }
      LUMICE_ColorPredicate probe{};
      if (!FillColorPredicate(&probe, ref)) {
        GUI_LOG_WARNING("[FileIO] raypath_color[{}].match[{}] predicate not a single atom (\"{}\"); skipped.", i, j,
                        ref.predicate_text);
        continue;
      }
      keep_refs[i].push_back(j);
    }
    if (static_cast<int>(keep_refs[i].size()) > LUMICE_MAX_CONFIG_COLOR_REFS) {
      if (color_overflow != nullptr) {
        color_overflow->class_index = i;
        color_overflow->ref_index = LUMICE_MAX_CONFIG_COLOR_REFS;
        color_overflow->class_over_cap = false;
      }
      return false;
    }
  }
  if (n_classes == 0) {
    // Mono-only state: touch nothing. Neither SetColorMode nor AddColorClass may run, or the
    // scene grows a raypath_color key and stops being byte-identical to the pre-v4.7 wire form
    // (the same "count == 0 -> omit" isomorphism the shared JSON encoder keeps).
    return true;
  }
  // raypath_color_mode: pass through verbatim; the Scene validates the enum range.
  if (LUMICE_SceneSetColorMode(scene, state.raypath_color_mode) != LUMICE_OK) {
    return false;
  }
  for (int i = 0; i < n_classes; i++) {
    const auto& cls = state.raypath_color[i];
    LUMICE_ColorClass dst{};
    dst.color[0] = cls.color[0];
    dst.color[1] = cls.color[1];
    dst.color[2] = cls.color[2];
    dst.combine = cls.combine;  // 0 (any) / 1 (all) — matches LUMICE_COLOR_COMBINE_*
    dst.visible = cls.visible ? 1 : 0;
    dst.solo = cls.solo ? 1 : 0;
    int m = 0;
    for (int j : keep_refs[i]) {
      const auto& ref = cls.match[j];
      LUMICE_ColorClassRef& dref = dst.match[m++];
      dref.layer = ref.layer_idx;
      dref.crystal = crystal_pool_to_core.at(ref.crystal_pool_id);
      // FillColorPredicate already validated this ref in the pre-check; assumed to succeed.
      (void)FillColorPredicate(&dref.predicate, ref);
    }
    dst.match_count = m;
    int class_id = -1;
    if (LUMICE_SceneAddColorClass(scene, &dst, &class_id) != LUMICE_OK) {
      return false;
    }
  }
  return true;
}

namespace {

// Copy an angle list into one of LUMICE_RenderParam's fixed-capacity grid arrays, giving every
// entry the same appearance. The GUI has one colour picker and one alpha slider per family, while
// core's schema styles each line individually — the GUI is a restricted special case of it, and
// repeating the shared values is how that restriction is expressed. `width` is left at core's
// GridLineParam default: nothing reads it (the mask generator derives its own half-width), so
// writing the GUI's line width there would export a number that changes no pixel.
// Caller guarantees angles.size() <= LUMICE_MAX_CONFIG_GRID_LINES.
void FillGridLines(const std::vector<float>& angles, const float color[3], float alpha, LUMICE_GridLine* out,
                   int* out_count) {
  const int n = std::min(static_cast<int>(angles.size()), LUMICE_MAX_CONFIG_GRID_LINES);
  for (int k = 0; k < n; k++) {
    out[k].value = angles[static_cast<size_t>(k)];
    out[k].width = 1.0f;  // core GridLineParam::width_ default
    out[k].opacity = alpha;
    std::copy(color, color + 3, std::begin(out[k].color));
  }
  *out_count = n;
}

}  // namespace

std::map<int, int> ComputeCrystalPoolToCoreIdMap(const std::vector<Layer>& layers) {
  std::map<int, int> pool_to_core;
  const int layer_n = static_cast<int>(std::min(layers.size(), static_cast<size_t>(LUMICE_MAX_CONFIG_SCATTER_LAYERS)));
  for (int i = 0; i < layer_n; i++) {
    const auto& layer = layers[i];
    const int entry_n =
        static_cast<int>(std::min(layer.entries.size(), static_cast<size_t>(LUMICE_MAX_CONFIG_SCATTER_ENTRIES)));
    for (int k = 0; k < entry_n; k++) {
      const int pool_id = layer.entries[k].crystal_id;
      if (pool_to_core.count(pool_id) != 0) {
        continue;
      }
      if (static_cast<int>(pool_to_core.size()) >= LUMICE_MAX_CONFIG_CRYSTALS) {
        // Capacity: BuildScene truncates THIS layer's entries from here, and later layers can
        // still reference crystals already mapped — so stop this layer, not the walk.
        break;
      }
      // The scene numbers crystals by insertion order (LUMICE_SceneAddCrystal writes
      // arr.size() as the id), which is this map's size at the moment of insertion.
      pool_to_core.emplace(pool_id, static_cast<int>(pool_to_core.size()));
    }
  }
  return pool_to_core;
}

std::map<int, int> ComputeCrystalPoolToCoreIdMap(const SceneDocument& state) {
  return ComputeCrystalPoolToCoreIdMap(state.layers);
}

LUMICE_RayCount SimRayCount(const SimConfig& sim) {
  return static_cast<LUMICE_RayCount>(sim.ray_num_millions * 1e6);
}

ScenePtr BuildScene(const SceneDocument& state, SceneIntent intent, FilterOverflowInfo* overflow,
                    ColorClassOverflowInfo* color_overflow, GridOverflowInfo* grid_overflow) {
  ScenePtr scene(LUMICE_SceneCreate());
  if (!scene) {
    GUI_LOG_WARNING("[FileIO] BuildScene: LUMICE_SceneCreate failed");
    return nullptr;
  }

  // ID-pool model: walk entries, dedupe by pool id, emit one scene crystal per reachable pool
  // slot. Filters map pool_id -> main_id (the id a scattering entry references; the complex id
  // for an expanded multi-segment/multi-value filter). Both maps now store the id the SCENE
  // assigned (its out_id) rather than one the GUI computed: the pre-handle code derived crystal
  // ids as `pool_id + 1` and ran its own filter-id counter purely to fill LUMICE_Config's arrays
  // consistently. The Scene owns id assignment (lumice_scene.h: "The Scene assigns this id itself and
  // IGNORES any `.id` field on the incoming POD"), so those two counters are gone. Ids stay
  // insertion-ordered either way, so the dedupe walk below is unchanged.
  // pool_id -> scene crystal id, decided BEFORE the walk by the same rule the walk follows (see
  // the declaration): the walk adds each mapped crystal on first reference and checks that the
  // scene numbered it as the map says, so the map the analysis panel reads is the numbering the
  // committed scene actually has — asserted at the one place the two meet, not assumed.
  const std::map<int, int> crystal_pool_to_core = ComputeCrystalPoolToCoreIdMap(state);
  std::map<int, bool> crystal_added;
  std::map<int, int> filter_pool_to_core;  // pool_id -> main_id
  int filter_count = 0;                    // filters added so far (ABI capacity pre-check)

  const int layer_n =
      static_cast<int>(std::min(state.layers.size(), static_cast<size_t>(LUMICE_MAX_CONFIG_SCATTER_LAYERS)));
  for (int i = 0; i < layer_n; i++) {
    const auto& layer = state.layers[i];
    // One layer is assembled on the stack exactly as before, then handed to the Scene in a
    // single Add (which deep-copies it) instead of being written into out->scattering[i].
    LUMICE_ScatterLayer dst_layer{};
    dst_layer.probability = layer.probability;
    dst_layer.entry_count =
        static_cast<int>(std::min(layer.entries.size(), static_cast<size_t>(LUMICE_MAX_CONFIG_SCATTER_ENTRIES)));
    for (int k = 0; k < dst_layer.entry_count; k++) {
      const auto& entry = layer.entries[k];

      auto it_c = crystal_pool_to_core.find(entry.crystal_id);
      if (it_c == crystal_pool_to_core.end()) {
        // Scene crystal capacity reached (the map stopped at exactly this reference) — truncate
        // entries from this point.
        dst_layer.entry_count = k;
        break;
      }
      const int cid = it_c->second;
      if (!crystal_added[static_cast<size_t>(entry.crystal_id)]) {
        LUMICE_CrystalParam param{};
        FillCrystalParam(state.crystals[entry.crystal_id], &param);
        int scene_cid = -1;
        if (LUMICE_SceneAddCrystal(scene.get(), &param, &scene_cid) != LUMICE_OK) {
          GUI_LOG_WARNING("[FileIO] BuildScene: LUMICE_SceneAddCrystal rejected crystal pool {}", entry.crystal_id);
          return nullptr;
        }
        if (scene_cid != cid) {
          // The scene's numbering rule and ComputeCrystalPoolToCoreIdMap's have parted — a
          // committed config would then name crystals the analysis panel maps to other slots.
          // Fail the build loudly rather than commit a scene the GUI's own map cannot read.
          GUI_LOG_ERROR("[FileIO] BuildScene: scene assigned crystal id {} to pool {} but the pool map expected {}",
                        scene_cid, entry.crystal_id, cid);
          return nullptr;
        }
        crystal_added[static_cast<size_t>(entry.crystal_id)] = true;
      }
      dst_layer.entries[k].crystal_id = cid;
      // enabled=false is translated here — the single GUI->core assembly point — into the
      // proportion=0 the engine already handles (trace_backend.hpp: such a (layer, ci) never
      // reaches MakeCrystal). entry.proportion itself is left alone, so the user's stored weight
      // survives a disable/enable round trip. Both SceneIntents get the same translation: a
      // scene exported for the CLI must reproduce what the preview actually renders, and the core
      // JSON schema has no "enabled" key, so proportion=0 is the only faithful expression of it.
      dst_layer.entries[k].proportion = entry.enabled ? entry.proportion : 0.0f;

      if (entry.filter_id.has_value()) {
        int fpool = *entry.filter_id;
        int fid = -1;
        auto it_f = filter_pool_to_core.find(fpool);
        if (it_f != filter_pool_to_core.end()) {
          fid = it_f->second;
        } else {
          int main_id = -1;
          const FilterExpansionOutcome outcome =
              ExpandFilterToScene(state.filters[fpool], scene.get(), &filter_count, &main_id);
          if (outcome == FilterExpansionOutcome::kAttached) {
            filter_pool_to_core.emplace(fpool, main_id);
            fid = main_id;
          } else if (outcome == FilterExpansionOutcome::kNoFilter) {
            // The filter states nothing (every row blank), so this entry commits with no filter —
            // the same state as an entry whose filter_id was never set, which is the `else` arm
            // below. Cached as -1 under the pool id for the same reason the attached case caches
            // its id: a pool entry referenced from several sites must expand once and reach every
            // site as the same answer.
            filter_pool_to_core.emplace(fpool, -1);
            fid = -1;
          } else {
            // Exceeded ABI bounds (clause / term / filter capacity). Bail out immediately so the
            // caller keeps the old committed state rather than commit a truncated config — the
            // half-built scene dies with the ScenePtr, so there is nothing to unwind.
            // Capture the current (layer, entry, filter name) so the caller can locate the
            // offending filter. Only the FIRST reference is reported — if the same filter pool
            // id is used at multiple sites, later ones are not surfaced (they share content).
            if (overflow != nullptr) {
              overflow->layer_index = i;
              overflow->entry_index = k;
              overflow->filter_name = state.filters[fpool].name;
            }
            return nullptr;
          }
        }
        dst_layer.entries[k].filter_id = fid;
      } else {
        dst_layer.entries[k].filter_id = -1;
      }
    }
    int layer_id = -1;
    if (LUMICE_SceneAddScatterLayer(scene.get(), &dst_layer, &layer_id) != LUMICE_OK) {
      GUI_LOG_WARNING("[FileIO] BuildScene: LUMICE_SceneAddScatterLayer rejected layer {}", i);
      return nullptr;
    }
  }

  // Renderer — single renderer always emitted.
  // NOTE: GUI enforces single renderer; if multi-renderer support is added, revisit this
  // loop-of-one structure.
  {
    const auto& r = state.renderer;
    const bool for_export = intent == SceneIntent::kJsonExport;
    LUMICE_RenderParam dst{};
    int res = kSimResolutions[r.sim_resolution_index];
    // Canvas. Both arms measure in the same unit (the simulation resolution the user picked), and
    // the two arms agree numerically whenever the display preset names no ratio — that agreement is
    // a coincidence of the fallback, NOT a coupling. Do not collapse the branches:
    //   kSimCommit  — 2:1 is REQUIRED. Core renders one full-sky dual equal-area texture and the
    //                 preview shader reprojects it; any other shape would resample the sky.
    //   kJsonExport — the CLI draws directly into this canvas, so it has to be the shape the user
    //                 framed the picture in (Display group's aspect preset + portrait toggle).
    dst.resolution_w = res * 2;
    dst.resolution_h = res;
    if (for_export) {
      // GetAspectRatio returns 0 for kFree and kMatchBg, the two presets that name no ratio: kFree
      // is whatever the window was dragged to and kMatchBg follows a background image loaded at
      // runtime. Neither is reproducible from the saved document — an exported config that encoded
      // "however wide the window happened to be" would render a different picture on the next
      // machine — so those two keep the 2:1 fallback above rather than inventing a number.
      float ratio = GetAspectRatio(state.aspect_preset);
      ratio = ApplyAspectOrientation(state.aspect_preset, state.aspect_portrait, ratio);
      if (ratio > 0.0f) {
        const int long_edge = static_cast<int>(std::lround(res * std::max(ratio, 1.0f / ratio)));
        dst.resolution_w = ratio >= 1.0f ? long_edge : res;
        dst.resolution_h = ratio >= 1.0f ? res : long_edge;
      }
    }
    // doc/rendering/ev-pipeline-architecture.md §2.4/§4 — the ONE field where the two
    // SceneIntent arms differ, and the reason SceneIntent exists at all:
    //
    // kSimCommit (GUI Run): intensity_factor must stay at RenderConfig::intensity_factor_'s
    // default (config/render_config.hpp's 1.0f; bound as a literal here because the GUI API
    // boundary forbids src/gui/ from including core/config headers — if that default ever
    // changes, sync this). GUI manual + auto EV are carried entirely by the display-time path:
    // mono via a shader uniform (app.cpp RefreshPreviewParams), composite via
    // LUMICE_SetCompositeExposure (pushed every frame from RenderPreviewPanel as
    // display_exposure_scale, feeding the compositor's single shared exposure scalar
    // s = ExposureScale() × display_exposure_scale). Baking 2^exposure_offset here would
    // double-apply manual EV on any re-run with EV != 0.
    //
    // kJsonExport (Save Config JSON): must bake 2^exposure_offset, because the CLI has no
    // display-time EV concept — re-rendering the exported config has to reproduce the
    // brightness the user is looking at (the Save Config semantic promise).
    dst.intensity_factor = intent == SceneIntent::kJsonExport ? std::pow(2.0f, r.exposure_offset) : 1.0f;
    // ev_mode does NOT split by intent, unlike intensity_factor directly above, and the reason is
    // that they are different kinds of thing. intensity_factor splits because kSimCommit's mono
    // preview bypasses the server's baking entirely and re-applies EV client-side, so baking it
    // twice would double it. ev_mode is not "whether EV is applied", it is "which anchor it is
    // measured from" — and under kSimCommit the composite preview consumes the server's answer
    // for real (LUMICE_SetCompositeExposure feeds display EV on top of it). Neutralizing it on
    // that arm would leave the composite preview anchored differently from the image the same
    // document exports.
    dst.ev_mode = r.ev_mode == 1 ? LUMICE_EV_MODE_ABSOLUTE : LUMICE_EV_MODE_RELATIVE;
    // overlap SPLITS by intent, and it is the projection block's rule applied to a field that
    // happens to sit above it. kSimCommit needs the band: the preview shader blends the two
    // hemispheres of the source TEXTURE across it (sampleDualFisheye reads u_max_abs_dz /
    // u_r_scale), so the texture has to carry sky past each equator. The PICTURE the user sees
    // has no band: the shader's own dual-fisheye target projection (dualFisheyeInverse) maps each
    // disc to exactly one hemisphere and knows nothing of the overlap. An export that carried it
    // would have the CLI draw each disc 4 % larger than the screen shows — the horizon a dozen
    // pixels inside the rim instead of on it, every curve and marker scaled with it — which is a
    // picture the user never looked at. 0 is what the screen shows.
    dst.overlap = intent == SceneIntent::kJsonExport ? 0.0f : kDualFisheyeOverlap;
    // ===== The projection block: where the two intents describe two different things =====
    //
    // These fields once carried kSimCommit's values on BOTH arms, which made the exported config a
    // transcript of the GUI's internal simulation policy rather than of the picture the user was
    // looking at. A user viewing linear/55deg got a dual equal-area full-sky config, and
    // grid.horizon was not merely dropped but INVERTED: the export drew a horizon line the user had
    // switched off. The two arms answer two different questions and now diverge:
    //
    //   kSimCommit  — "what texture must core produce for the preview shader to reproject?"
    //                 Invariant: a fixed dual equal-area / fov 180 / visible=full / black-background
    //                 full-sky texture, INDEPENDENT of every view setting. The user's
    //                 lens/fov/view/visible/background are shader uniforms applied at display time
    //                 (app.cpp RefreshPreviewParams -> preview_renderer.cpp), so pushing them into
    //                 the simulation would crop and reproject the sky twice.
    //   kJsonExport — "what would the CLI have to be told to draw the picture on screen?"
    //                 Invariant: every field below reflects SceneDocument, because the CLI has no
    //                 display-time reprojection stage at all — whatever is not in the config is
    //                 not in the image. The one documented exception left is lens_shift (no GUI
    //                 control); the front-hemisphere clip used to be a second one and is not any
    //                 more — it has a core field now and is written below like every other.
    if (for_export) {
      // Both index the same enumeration by construction: kLensTypeNames is declared "order must
      // match Core's LensParam::LensType enum" (gui_state.hpp) and LUMICE_LENS_TYPE_* is that enum
      // (lumice_scene.h), so the GUI's combo index IS the C API constant. Same for kVisibleNames
      // {Upper,Lower,Full} vs LUMICE_VISIBLE_{UPPER,LOWER,FULL} = {0,1,2}.
      dst.lens_type = r.lens_type;
      dst.lens_fov = r.fov;
      dst.visible = r.visible;
      // The second clip, ANDed with `visible` on both sides of the seam. It is a plain bool here
      // and an int over the ABI, so it is the one Display-group field that needs a conversion
      // rather than a pass-through. NOT the stored r.front, for the same reason as roll below: under
      // a lens the clip does not apply to, the preview draws no clip while r.front keeps the user's
      // choice for switching back, and the CLI must be told what the screen shows.
      dst.front = EffectiveFrontForLens(r.lens_type, r.front) ? 1 : 0;
      dst.view_azimuth = r.azimuth;
      dst.view_elevation = r.elevation;
      // NOT the stored r.roll: under the Globe lens the preview renders roll=0 while keeping the
      // user's value stashed for when they switch back (EffectiveRollForLens, gui_state.hpp), so
      // the stored value is one the user is not currently seeing. Exporting it would tilt the CLI
      // image against the preview. Same helper every other roll fill site uses.
      dst.view_roll = EffectiveRollForLens(r.lens_type, r.roll);
      // The globe's far-side fade, as the user set it: the CLI's globe forward projection applies
      // the same weight (lm_proj::GlobeBackFadeWeight) the preview shader does. Every other lens
      // ignores it on both sides. Written on THIS arm only — see the kSimCommit arm below.
      dst.globe_back_fade = r.globe_back_fade;
      // RenderConfig::background is sRGB (what the colour picker shows); LUMICE_RenderParam's is
      // linear RGB, because core adds it to radiance before the transfer curve. Same conversion
      // app.cpp / app_panels.cpp apply when they push the picker colour at the preview.
      SrgbToLinearRgb(r.background, dst.background);
      // The print mode, both halves, same conversion and same reason as `background` above: the
      // GUI holds sRGB, LUMICE_RenderParam holds linear. Written on THIS arm only — the kSimCommit
      // arm renders a fixed texture that is deliberately independent of SceneDocument, so it leaves
      // both at the zeroed struct's values, exactly as it leaves `background`.
      dst.tone = r.tone == 1 ? LUMICE_TONE_PRINT : LUMICE_TONE_SCREEN;
      SrgbToLinearRgb(r.paper, dst.paper);
      // The display mode, on this arm only and for tone's reason: it describes the picture, and the
      // kSimCommit texture is deliberately independent of how the picture is shown — which is also
      // why the GUI, not the server, is the one that sets the composite aside while it is on
      // (app.cpp's SyncFromPoller).
      dst.display_mode = r.display_mode == 1 ? LUMICE_DISPLAY_MODE_CHANNEL_BR : LUMICE_DISPLAY_MODE_NORMAL;
      // The horizon line is the one annotation core actually draws, and its GUI switch lives
      // outside RenderConfig (SceneDocument's overlay group). Reading it is what stops the export from
      // asserting a line the user turned off.
      dst.horizon = state.show_horizon_line ? 1 : 0;
      // The three TEXT-label switches, each read from the GUI control that owns it. Until v4.21
      // there was nothing on the CLI side to write them into — core had no font — so the preview
      // could show numbers an exported render never drew. It can now.
      //
      // Read from the *_label switch and NOT from the *_line one beside it: they are separately
      // settable in the GUI, and collapsing them here would export text the user had turned off
      // (or drop text they had turned on), which is the same class of defect `horizon` itself once
      // had when the export wrote the inverse of its switch.
      dst.horizon_label = state.show_horizon_label ? 1 : 0;
      dst.grid_label = state.show_grid_label ? 1 : 0;
      dst.angular_dist_label = state.show_sun_circles_label ? 1 : 0;
      // Angular-distance circles, same story as the horizon and gated the same way: the switch is
      // an overlay-group field, so an export that ignored it would draw circles the user turned
      // off. What differs from the horizon is that these carry data, not just a flag — the angles
      // are the user's own list.
      //
      // TWO SWITCHES, TWO FIELDS. The angle list is filled when EITHER switch is on, because the
      // list is what both of them need — core draws a family's numbers off the same angles it draws
      // its lines from — and `angular_dist_line` then says which of the two the user actually
      // asked for. Reading only the line switch for the list is what this arm used to do, and it
      // dropped the numbers of anyone who had turned the lines off and the labels on; filling the
      // list unconditionally would instead draw lines they had switched off. Neither trade is
      // needed any more: core grew a per-family line flag in v4.26, which is what makes "labels
      // without lines" expressible at all.
      //
      // Every entry gets the SAME colour and opacity because the GUI has one colour picker and one
      // alpha slider for the whole set; core's schema styles each line individually and the GUI is
      // a restricted special case of it, not the other way round. The width field is left at its
      // default: nothing reads it (the mask generator derives its own half-width), so writing the
      // GUI's line width there would export a number that changes no pixel.
      // No overflow check here, unlike the grid below: `state.sun_circle_angles` is not an expanded
      // list, it is the user's own typed list, and it is capped at `kMaxAnnotationCircles` (16) the moment
      // an angle is added (gui_constants.hpp / angular_dist_rules.hpp) — well under
      // `LUMICE_MAX_CONFIG_GRID_LINES` (64). Widening this gate to `|| label` therefore does not
      // open a reachable overflow path the way it does for the grid, whose list is FOV-derived and
      // can genuinely exceed the ABI cap; there is nothing to refuse here.
      dst.angular_dist_count = 0;
      if (state.show_sun_circles_line || state.show_sun_circles_label) {
        FillGridLines(state.sun_circle_angles, state.sun_circles_color, state.sun_circles_alpha, dst.angular_dist,
                      &dst.angular_dist_count);
      }
      dst.angular_dist_line = state.show_sun_circles_line ? 1 : 0;
      // The view circles — the same family shape about the optical axis, filled by the same rule
      // and with the same "no overflow check" argument: `state.view_dist_angles` is a typed list
      // capped at kMaxAnnotationCircles the moment an angle is added. Nothing here names the axis:
      // the CLI derives it from render.view, which this arm already writes.
      dst.view_dist_label = state.show_view_dist_label ? 1 : 0;
      dst.view_dist_count = 0;
      if (state.show_view_dist_line || state.show_view_dist_label) {
        FillGridLines(state.view_dist_angles, state.view_dist_color, state.view_dist_alpha, dst.view_dist,
                      &dst.view_dist_count);
      }
      dst.view_dist_line = state.show_view_dist_line ? 1 : 0;
      // The coordinate grid — parallels and meridians. Same gating and same shared-appearance
      // story as the circles above, with one difference that matters: the angles are NOT a list
      // the user typed. The GUI derives them from ONE FOV-adaptive step (ComputeGridStep), and
      // this is where that display-side convenience is expanded into the explicit list core's
      // schema is built on. The expansion functions are shared with the preview's own annotation
      // request, so the exported list is the same list the screen is showing.
      dst.elevation_grid_count = 0;
      dst.longitude_grid_count = 0;
      dst.elevation_line = state.show_grid_line ? 1 : 0;
      dst.longitude_line = state.show_grid_line ? 1 : 0;
      // One GUI switch writes both core fields: the panel has a single grid line control, exactly
      // as it has a single grid label control. Core splits the two families because its schema
      // splits their angle lists; a hand-written config can therefore draw the parallels without
      // the meridians, which is expressiveness the GUI does not offer and does not need to.
      if (state.show_grid_line || state.show_grid_label) {
        const float step = ComputeGridStep(r.fov);
        const std::vector<float> elevation = ComputeGridElevationAngles(step);
        const std::vector<float> longitude = ComputeGridLongitudeAngles(step);
        // Refuse rather than truncate. A narrow FOV picks a fine step and the meridian list
        // overflows the ABI cap with no unusual document involved (72 lines at a 20 deg FOV), so
        // this is a reachable state, not a defensive branch — and a silently shortened grid would
        // be a CLI render that differs from the screen while reporting success.
        // Inside the widened gate, so it also covers the state that gate made reachable: labels on,
        // lines off. The list is expanded there too, so it can overflow there too, and a refusal is
        // the same right answer — the alternative would be a truncated set of NUMBERS instead of a
        // truncated set of lines.
        const GridOverflowInfo::Family over = elevation.size() > static_cast<size_t>(LUMICE_MAX_CONFIG_GRID_LINES) ?
                                                  GridOverflowInfo::Family::kElevation :
                                              longitude.size() > static_cast<size_t>(LUMICE_MAX_CONFIG_GRID_LINES) ?
                                                  GridOverflowInfo::Family::kLongitude :
                                                  GridOverflowInfo::Family::kNone;
        if (over != GridOverflowInfo::Family::kNone) {
          if (grid_overflow) {
            grid_overflow->family = over;
            grid_overflow->count =
                static_cast<int>(over == GridOverflowInfo::Family::kElevation ? elevation.size() : longitude.size());
          }
          GUI_LOG_WARNING("[FileIO] BuildScene: grid line count {} exceeds the export limit {}",
                          over == GridOverflowInfo::Family::kElevation ? elevation.size() : longitude.size(),
                          LUMICE_MAX_CONFIG_GRID_LINES);
          return nullptr;
        }
        FillGridLines(elevation, state.grid_color, state.grid_alpha, dst.elevation_grid, &dst.elevation_grid_count);
        FillGridLines(longitude, state.grid_color, state.grid_alpha, dst.longitude_grid, &dst.longitude_grid_count);
      }
      // The reference-point markers. Unlike the three line families they carry no angle list —
      // each id names a fixed direction — so the only data is which ids are on and what colour
      // each is. The colour needs no conversion: this field is sRGB, the convention every
      // LUMICE_GridLine.color follows and `background` does not.
      //
      // ALL SIX SLOTS ARE FILLED, with `enabled` carrying the switch, rather than only the ones the
      // user has switched on. Two reasons, both about what the CLI then does with the document:
      //   * the arbitration in render.cpp is "a NON-EMPTY markers list wins outright; the legacy
      //     zenith_nadir field is consulted only when the list is empty". Filtering to enabled
      //     entries would make a document with all six off fall through to that legacy branch —
      //     so which code path renders the export would depend on how many boxes the user ticked.
      //     A constant six takes the same branch every time;
      //   * an unticked marker keeps its colour in the exported config, so a user editing the JSON
      //     turns one on by flipping `enabled` rather than by reconstructing an entry. That is also
      //     what makes the export a faithful record of the panel rather than of its output.
      // markers_count is bounded by construction: LUMICE_MAX_CONFIG_MARKERS is exactly the id
      // space, and one entry per id cannot repeat one (which core rejects rather than dedupes).
      static_assert(LUMICE_MAX_CONFIG_MARKERS >= 6, "every marker id must fit in LUMICE_RenderParam::markers[]");
      for (int i = 0; i < kDocumentMarkerCount; ++i) {
        dst.markers[i].id = i;
        dst.markers[i].enabled = state.markers[i].show ? 1 : 0;
        std::copy(std::begin(state.markers[i].color), std::end(state.markers[i].color),
                  std::begin(dst.markers[i].color));
      }
      dst.markers_count = 6;
      dst.markers_radius_px = state.markers_radius_px;
      dst.markers_opacity = state.markers_alpha;
      // dst.zenith_nadir is deliberately LEFT AT ZERO on this arm, which it never used to be: the
      // GUI now describes its whole marker set through markers[], and the arbitration above means
      // a legacy field written beside it would be dead weight that only misleads a reader of the
      // exported JSON. It is therefore no longer a field the two intent arms diverge on — both
      // leave it zero (test_scene_commit_chain.cpp's kDivergingKeys says so).
    } else {
      // v4.11: LUMICE_RenderParam carries the full renderer description, so the values the C API
      // used to hardcode while re-encoding a renderer now have to be stated here.
      dst.lens_type = LUMICE_LENS_TYPE_DUAL_FISHEYE_EQUAL_AREA;  // was hardcoded in RendererToJson
      dst.lens_fov = 180.0f;                                     // was hardcoded in RendererToJson
      dst.visible = LUMICE_VISIBLE_FULL;                         // was hardcoded in RendererToJson
      // Same invariant as `visible` above, for the same reason: the commit arm asks core for an
      // UNCROPPED full-sky texture and the preview shader applies the user's front clip at display
      // time (u_front). Stated rather than left to the zero-init, so the two arms read as one
      // deliberate divergence instead of an omission.
      dst.front = 0;
      // Left 0 on this arm for the same reason as `front`: the texture is dual equal-area, which
      // ignores the field anyway, and the preview shader applies the user's value at display time
      // (u_globe_back_fade). Stated so the divergence reads as deliberate.
      dst.globe_back_fade = 0.0f;
      dst.horizon = 1;  // this arm annotates the texture itself; see kDivergingKeys
      // Core's defaults for the three family line switches, stated rather than left to the
      // zero-init — which would mean the opposite (see the WARNING at the fields in lumice_scene.h).
      // Unobservable on this arm either way: it writes no angle list, so there is no line for the
      // flags to gate. Written for the same reason `front` and `visible` above are: so the two
      // arms read as one deliberate divergence rather than as an omission on this one.
      dst.elevation_line = 1;
      dst.longitude_line = 1;
      dst.angular_dist_line = 1;
      dst.view_dist_line = 1;
      // view / background keep their zero-initialized values, matching both the pre-v4.11
      // hardcoded encoding and core's defaults.
    }
    // Intent-independent. Never encoded pre-v4.11, so there is no prior hardcoded value to
    // reproduce: take core's authoritative defaults instead. {-1,-1,-1} is
    // RenderConfig::ray_color_'s "use the natural spectral color" sentinel — a zero-initialized
    // {0,0,0} would tint every ray black. It does NOT split by intent because the sentinel already
    // IS what the GUI displays: the preview draws the natural spectral colour, and the GUI's own
    // tint control does not reach the renderer at all.
    dst.ray_color[0] = dst.ray_color[1] = dst.ray_color[2] = -1.0f;
    // lens_shift stays zero on BOTH arms — deliberately asymmetric with everything above, and the
    // asymmetry is that there is nothing to be asymmetric about: the GUI exposes no lens-shift
    // control anywhere, so there is no user-visible value for the export arm to be honest about.
    // If one is ever added, this is the line that has to stop being a comment.
    //
    // All four annotation families — the three line lists and the six reference-point markers —
    // stay zero on the kSimCommit arm, and deliberately: that arm asks core for a TEXTURE the
    // preview then re-projects and draws its own overlay on top of, so an annotation baked into it
    // would be drawn twice. Same reason dst.horizon is unconditionally 1 there. The export arm
    // above fills all four, which is what makes them the divergence set
    // test_scene_commit_chain.cpp's kDivergingKeys pins.
    //
    // The marker block leaving its appearance fields at zero on this arm is harmless for the same
    // reason the empty lists are: with markers_count = 0 nothing reads them, and an empty list
    // falling through to a zeroed zenith_nadir draws nothing either. It is NOT the same statement
    // as the JSON decoders' "a missing key means core's defaults" — that one is about a document,
    // this one about a struct the commit arm fills itself.
    //
    // grid.elevation and grid.longitude used to carry a longer caveat here — that the GUI's one
    // FOV-adaptive step and core's explicit per-line list were two models nobody had reconciled.
    // They are reconciled now, in favour of core's: the list is the model, and the adaptive step
    // is a display-side convenience the export arm expands through ComputeGridElevationAngles /
    // ComputeGridLongitudeAngles. The shared appearance core's schema styles per line is expressed
    // by repeating the GUI's single colour and alpha, exactly as grid.angular_dist does.
    int renderer_id = -1;
    if (LUMICE_SceneAddRenderer(scene.get(), &dst, &renderer_id) != LUMICE_OK) {
      GUI_LOG_WARNING("[FileIO] BuildScene: LUMICE_SceneAddRenderer failed");
      return nullptr;
    }
  }

  // The GUI fixes the active source at azimuth zero. Lamp import rotates world-frame
  // camera/crystal bearings into this frame, leaving beam-local azimuth untouched.
  LUMICE_LightGeometry geometry{};
  if (state.use_lamp) {
    geometry.type = LUMICE_LIGHT_LAMP;
    const auto& l = state.lamp;
    geometry.u.lamp = { l.altitude,
                        0,
                        l.distance,
                        l.radius,
                        { l.beam_enabled, l.beam_half_angle, l.beam_tilt, l.beam_azimuth },
                        { l.range, l.has_z_min, l.z_min, l.has_z_max, l.z_max, l.extinction_per_km / 1000.0f } };
  } else {
    geometry.type = LUMICE_LIGHT_SUN;
    geometry.u.sun = { state.sun.altitude, 0, state.sun.diameter };
  }
  const auto& spectrum = ActiveSpectrum(state);
  const char* spectrum_name = "D65";
  const bool use_custom_spectrum = spectrum.spectrum_index == kCustomSpectrumIndex && !spectrum.custom_spectrum.empty();
  if (!use_custom_spectrum && spectrum.spectrum_index >= 0 && spectrum.spectrum_index < kSpectrumCount) {
    spectrum_name = kSpectrumNames[spectrum.spectrum_index];
  }
  if (LUMICE_SceneSetLightGeometry(scene.get(), &geometry) != LUMICE_OK ||
      LUMICE_SceneSetSpectrumPreset(scene.get(), spectrum_name) != LUMICE_OK) {
    GUI_LOG_WARNING("[FileIO] BuildScene: invalid active light geometry or spectrum");
    return nullptr;
  }
  if (use_custom_spectrum) {
    // Discrete custom spectrum overrides the string, matching the core config's own rule.
    // SetCustomSpectrum is only called in this branch: calling it with
    // count == 0 would CLEAR the spectrum back to "D65" and clobber the preset name above.
    int n = std::min(static_cast<int>(spectrum.custom_spectrum.size()), kSpectrumHardMax);
    if (static_cast<int>(spectrum.custom_spectrum.size()) > kSpectrumHardMax) {
      GUI_LOG_WARNING("[FileIO] custom spectrum truncated from {} to {} entries", spectrum.custom_spectrum.size(),
                      kSpectrumHardMax);
    }
    std::vector<LUMICE_SpectrumEntry> entries(static_cast<size_t>(n));
    for (int i = 0; i < n; i++) {
      entries[i].wavelength = spectrum.custom_spectrum[i].wavelength;
      entries[i].weight = spectrum.custom_spectrum[i].weight;
    }
    if (LUMICE_SceneSetCustomSpectrum(scene.get(), entries.data(), n) != LUMICE_OK) {
      GUI_LOG_WARNING("[FileIO] BuildScene: LUMICE_SceneSetCustomSpectrum failed");
      return nullptr;
    }
  }

  // Scene: simulation. geom_clock is passed 0 explicitly — the GUI has never set it (the
  // pre-handle path left the memset-0 field untouched) and exposes no control for it.
  if (LUMICE_SceneSetSimParams(scene.get(), state.sim.infinite ? 1 : 0, SimRayCount(state.sim), state.sim.max_hits,
                               /*geom_clock=*/0) != LUMICE_OK) {
    GUI_LOG_WARNING("[FileIO] BuildScene: LUMICE_SceneSetSimParams failed");
    return nullptr;
  }
  // Written on BOTH intents: the commit arm so the run allocates the way the document says, the
  // export arm so the exported config reproduces it — the key means the same thing on either
  // road, which is why it is not in test_scene_commit_chain.cpp's divergence table. Always
  // explicit, never omitted: omitting it would hand the decision to core's own default
  // (proportional), which is not the GUI document default (SimConfig).
  if (LUMICE_SceneSetRayAllocation(scene.get(), state.sim.ray_allocation_adaptive ?
                                                    LUMICE_RAY_ALLOCATION_ADAPTIVE :
                                                    LUMICE_RAY_ALLOCATION_PROPORTIONAL) != LUMICE_OK) {
    GUI_LOG_WARNING("[FileIO] BuildScene: LUMICE_SceneSetRayAllocation failed");
    return nullptr;
  }

  // Raypath color Step 3: raypath color classes. Reuses `crystal_pool_to_core` built above so
  // ref.crystal_pool_id (GUI pool index) resolves to the same scene crystal id the scattering
  // entries reference. Orphan/invalid refs are skipped at ref level; class-cap / ref-cap
  // overflow returns nullptr with color_overflow populated.
  if (state.exclusive_colors) {
    std::vector<unsigned> ids;
    for (const auto& layer : state.layers)
      for (const auto& entry : layer.entries)
        ids.push_back(entry.PopulationId());
    const auto err = LUMICE_SceneSetExclusiveColors(
        scene.get(), ExclusiveColorsJson(state, intent == SceneIntent::kJsonExport).dump().c_str(), ids.data(),
        static_cast<int>(ids.size()));
    if (err != LUMICE_OK) {
      GUI_LOG_WARNING("[FileIO] Cannot bind exclusive Colors to {} scattering entries (error {})", ids.size(),
                      static_cast<int>(err));
      return nullptr;
    }
  } else if (!AddColorClasses(state, crystal_pool_to_core, scene.get(), color_overflow)) {
    return nullptr;
  }

  return scene;
}


const char* ProjectWriterVersion() {
  return LUMICE_GetVersionString();
}

static_assert(kShapeScalarHeight == LUMICE_SHAPE_SCALAR_HEIGHT && kShapeScalarUpperH == LUMICE_SHAPE_SCALAR_UPPER_H &&
              kShapeScalarPrismH == LUMICE_SHAPE_SCALAR_PRISM_H && kShapeScalarLowerH == LUMICE_SHAPE_SCALAR_LOWER_H &&
              kShapeScalarFace0 == LUMICE_SHAPE_SCALAR_FACE_0 && kShapeScalarCount == LUMICE_SHAPE_SCALAR_COUNT);
static_assert(LUMICE_AXIS_SCALAR_ZENITH == 0 && LUMICE_AXIS_SCALAR_AZIMUTH == 1 && LUMICE_AXIS_SCALAR_ROLL == 2,
              "Document axis slot order must match the editor capability");
static_assert(kDocumentTonePrint == LUMICE_TONE_PRINT && kDocumentChannelBr == LUMICE_DISPLAY_MODE_CHANNEL_BR);
static_assert(kDocumentColorDominant == LUMICE_COLOR_MODE_DOMINANT &&
              kDocumentColorAdditive == LUMICE_COLOR_MODE_ADDITIVE &&
              kDocumentColorPainter == LUMICE_COLOR_MODE_PAINTER && kDocumentCombineAny == LUMICE_COLOR_COMBINE_ANY &&
              kDocumentCombineAll == LUMICE_COLOR_COMBINE_ALL);
DocumentValidation ValidateDocumentSummand(const std::string& text) {
  const auto result = ValidateSummandText(text, LUMICE_CRYSTAL_PYRAMID);
  const auto state = result.state == LUMICE_RAYPATH_VALID      ? DocumentValidation::kValid :
                     result.state == LUMICE_RAYPATH_INCOMPLETE ? DocumentValidation::kIncomplete :
                                                                 DocumentValidation::kInvalid;
  return { state, result.message };
}
std::vector<Factor> ParseDocumentSummand(const std::string& text) {
  return ParseSummandText(text);
}
std::string FormatDocumentSummand(const std::vector<Factor>& factors) {
  return FormatSummandText(factors);
}
std::string MigrateDocumentComma(const std::string& text) {
  return MigrateLegacyRaypathCommaConnector(text);
}
SumOfProducts DocumentLegacyRaypath(const RaypathParams& params) {
  return FromLegacyRaypath(params);
}
SumOfProducts DocumentLegacyEntryExit(const EntryExitParams& params) {
  return FromLegacyEntryExit(params);
}
const char* DocumentShapeKey(CrystalType kind, int slot) {
  return LUMICE_ShapeScalarSyncKeyName(kind == CrystalType::kPrism ? LUMICE_CRYSTAL_PRISM : LUMICE_CRYSTAL_PYRAMID,
                                       slot);
}
const char* DocumentAxisKey(int slot) {
  return LUMICE_AxisScalarKeyName(slot);
}
const char* DocumentWedgeKey(bool upper) {
  return LUMICE_ShapeWedgeAngleKeyName(upper);
}
const char* DocumentIndicesKey(bool upper) {
  return LUMICE_ShapeIndicesKeyName(upper);
}
void ConvertDocumentMiller(int h, int k, int l, int count, DocumentMillerState* state, float* angle, int* invalid) {
  LUMICE_MillerConversionState wire;
  LUMICE_ConvertMillerIndexToWedgeAngle(h, k, l, count, &wire, angle, invalid);
  switch (wire) {
    case LUMICE_MILLER_VALID:
      *state = DocumentMillerState::kValid;
      break;
    case LUMICE_MILLER_NO_CONE:
      *state = DocumentMillerState::kNoCone;
      break;
    case LUMICE_MILLER_INCOMPLETE:
      *state = DocumentMillerState::kIncomplete;
      break;
    default:
      *state = DocumentMillerState::kInvalid;
      break;
  }
}

}  // namespace lumice::gui
