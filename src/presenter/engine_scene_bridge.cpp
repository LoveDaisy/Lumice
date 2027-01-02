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
  // EELenBounds::max_len is only ever fed to a Core entry_exit max_len / parsed back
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
  // core field — Core front clipping, its own top-level "front" JSON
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

static void FillAxisDist(const AxisDist& src, LUMICE_Distribution* dst) {
  dst->type = AxisDistTypeToWire(src.type);
  dst->center = src.mean;
  dst->spread = src.std;
}

void FillCrystalParam(const CrystalConfig& c, LUMICE_CrystalShape* dst) {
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

enum class FilterExpansionOutcome { kAttached, kNoFilter, kOverflow };
static std::string SymmetryString(bool p, bool b, bool d) {
  return std::string(p ? "P" : "") + (b ? "B" : "") + (d ? "D" : "");
}
static json TermJson(const SimpleTermDesc& t) {
  json j;
  if (t.is_raypath) {
    j["type"] = t.raypath.empty() ? "none" : "raypath";
    if (!t.raypath.empty())
      j["raypath"] = t.raypath;
  } else {
    j["type"] = "entry_exit";
    if (t.entry != kEEWildcardSentinel)
      j["entry"] = ClampIdValue(t.entry, "entry");
    if (t.exit != kEEWildcardSentinel)
      j["exit"] = ClampIdValue(t.exit, "exit");
    if (t.min_len > 1)
      j["min_len"] = t.min_len;
    if (t.max_len >= 0)
      j["max_len"] = t.max_len;
  }
  return j;
}
static FilterExpansionOutcome ExpandFilterToScene(const FilterConfig& f, json& filters, int* filter_count,
                                                  int* out_main_id) {
  const auto ef = ExpandSopToClauses(f);
  if (ef.overflow)
    return FilterExpansionOutcome::kOverflow;
  if (ef.clauses.empty())
    return FilterExpansionOutcome::kNoFilter;
  size_t terms = 0;
  for (const auto& clause : ef.clauses)
    terms += clause.size();
  const bool single = IsDegenerateSingleTerm(ef);
  if (filters.size() + terms + (single ? 0 : 1) > LUMICE_MAX_CONFIG_FILTERS)
    return FilterExpansionOutcome::kOverflow;
  const auto add = [&](json j) {
    const int id = static_cast<int>(filters.size());
    j["id"] = id;
    j["action"] = FilterActionToString(f.action);
    j["symmetry"] = SymmetryString(f.sym_p, f.sym_b, f.sym_d);
    filters.push_back(std::move(j));
    return id;
  };
  json composition = json::array();
  for (const auto& clause : ef.clauses) {
    json ids = json::array();
    for (const auto& term : clause) {
      *out_main_id = add(TermJson(term));
      ids.push_back(*out_main_id);
    }
    composition.push_back(std::move(ids));
  }
  if (!single)
    *out_main_id = add({ { "type", "complex" }, { "composition", composition } });
  *filter_count = static_cast<int>(filters.size());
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

static bool FillColorPredicate(json* dst, const ColorClassRefConfig& ref) {
  *dst = json::object();
  const auto symmetry = SymmetryString(ref.sym_p, ref.sym_b, ref.sym_d);
  if (!symmetry.empty())
    (*dst)["symmetry"] = symmetry;
  const auto text = TrimRaypathSegment(ref.predicate_text);
  if (ref.match_all || text.empty())
    return true;
  const auto factors = ParseSummandText(text);
  if (factors.size() != 1)
    return false;
  const auto alternatives = FactorAlternatives(factors[0]);
  if (alternatives.size() != 1)
    return false;
  dst->update(TermJson(alternatives[0]));
  if ((*dst)["type"] == "none")
    dst->erase("type");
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
    if (cls.IsPopulationBase()) {
      rule["population"] = cls.population;
    } else {
      rule["combine"] = cls.IsDnf() ? "dnf" : cls.combine == kDocumentCombineAll ? "all" : "any";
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
        json pred;
        if (!FillColorPredicate(&pred, ref))
          return nullptr;
        item.update(pred);
        rule["match"].push_back(std::move(item));
      }
    }
    colors["classes"].push_back(std::move(rule));
  }
  return colors;
}

static bool AddColorClasses(const SceneDocument& state, const std::map<int, int>& crystal_pool_to_core, json& root,
                            ColorClassOverflowInfo* color_overflow) {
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
      json probe;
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
  const char* modes[] = { "dominant", "additive", "painter" };
  root["raypath_color"] = { { "mode", modes[std::clamp(state.raypath_color_mode, 0, 2)] },
                            { "classes", json::array() } };
  for (int i = 0; i < n_classes; ++i) {
    const auto& cls = state.raypath_color[i];
    json dst = { { "color", { cls.color[0], cls.color[1], cls.color[2] } },
                 { "combine", cls.combine == 1 ? "all" : "any" },
                 { "visible", cls.visible },
                 { "solo", cls.solo },
                 { "match", json::array() } };
    for (int j : keep_refs[i]) {
      const auto& ref = cls.match[j];
      json item;
      FillColorPredicate(&item, ref);
      item["layer"] = ref.layer_idx;
      item["crystal"] = crystal_pool_to_core.at(ref.crystal_pool_id);
      dst["match"].push_back(std::move(item));
    }
    root["raypath_color"]["classes"].push_back(std::move(dst));
  }
  return true;
}

namespace {
void FillGridLines(const std::vector<float>& angles, const float color[3], float alpha, float width_px, json& out,
                   int center = 0, int draw = 0) {
  const char* names[] = { "zenith", "nadir", "sun", "subsun", "anthelion", "antisolar" };
  for (float angle : angles) {
    json line = { { "value", angle },
                  { "width", 1 },
                  { "width_px", width_px },
                  { "opacity", alpha },
                  { "color", { color[0], color[1], color[2] } } };
    if (center)
      line["center"] = names[center - 1];
    if (draw)
      line["draw"] = draw;
    out.push_back(std::move(line));
  }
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
      // Assign stable insertion-order IDs shared by simulation and analysis.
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
  json root = { { "crystal", json::array() },
                { "filter", json::array() },
                { "render", json::array() },
                { "scene", { { "scattering", json::array() } } } };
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
    json dst_layer = { { "prob", layer.probability }, { "entries", json::array() } };
    const int entry_count =
        static_cast<int>(std::min(layer.entries.size(), static_cast<size_t>(LUMICE_MAX_CONFIG_SCATTER_ENTRIES)));
    for (int k = 0; k < entry_count; k++) {
      const auto& entry = layer.entries[k];

      auto it_c = crystal_pool_to_core.find(entry.crystal_id);
      if (it_c == crystal_pool_to_core.end()) {
        // Scene crystal capacity reached (the map stopped at exactly this reference) — truncate
        // entries from this point.
        break;
      }
      const int cid = it_c->second;
      if (!crystal_added[static_cast<size_t>(entry.crystal_id)]) {
        auto crystal = SerializeCrystal(state.crystals[entry.crystal_id], cid);
        if (state.use_lamp) {
          for (auto& axis : crystal["axis"]) {
            if (axis.is_object() && axis.value("std", 0.0f) == 0)
              axis = axis.at("mean");
          }
        }
        root["crystal"].push_back(std::move(crystal));
        crystal_added[static_cast<size_t>(entry.crystal_id)] = true;
      }
      json item = { { "crystal", cid } };
      // enabled=false is translated here — the single GUI->core assembly point — into the
      // proportion=0 the engine already handles (trace_backend.hpp: such a (layer, ci) never
      // reaches MakeCrystal). entry.proportion itself is left alone, so the user's stored weight
      // survives a disable/enable round trip. Both SceneIntents get the same translation: a
      // scene exported for the CLI must reproduce what the preview actually renders, and the core
      // JSON schema has no "enabled" key, so proportion=0 is the only faithful expression of it.
      item["proportion"] = entry.enabled ? entry.proportion : 0.0f;

      if (entry.filter_id.has_value()) {
        int fpool = *entry.filter_id;
        int fid = -1;
        auto it_f = filter_pool_to_core.find(fpool);
        if (it_f != filter_pool_to_core.end()) {
          fid = it_f->second;
        } else {
          int main_id = -1;
          const FilterExpansionOutcome outcome =
              ExpandFilterToScene(state.filters[fpool], root["filter"], &filter_count, &main_id);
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
        if (fid >= 0)
          item["filter"] = fid;
      }
      dst_layer["entries"].push_back(std::move(item));
    }
    root["scene"]["scattering"].push_back(std::move(dst_layer));
  }

  const auto& r = state.renderer;
  const bool for_export = intent == SceneIntent::kJsonExport;
  const int res = kSimResolutions[r.sim_resolution_index];
  int width = res * 2, height = res;
  if (for_export) {
    const float ratio =
        ApplyAspectOrientation(state.aspect_preset, state.aspect_portrait, GetAspectRatio(state.aspect_preset));
    if (ratio > 0) {
      const int long_edge = static_cast<int>(std::lround(res * std::max(ratio, 1.0f / ratio)));
      width = ratio >= 1 ? long_edge : res;
      height = ratio >= 1 ? res : long_edge;
    }
  }
  json renderer = { { "id", 0 },
                    { "resolution", { width, height } },
                    { "lens",
                      { { "type", for_export ? kLensDefinitions[r.lens_type].name : "dual_fisheye_equal_area" },
                        { "fov", for_export ? r.fov : 180.0f } } },
                    { "visible", for_export ? (r.visible == 0 ? "upper" :
                                               r.visible == 1 ? "lower" :
                                                                "full") :
                                              "full" },
                    { "front", for_export && EffectiveFrontForLens(r.lens_type, r.front) },
                    { "overlap", for_export ? 0.0f : kDualFisheyeOverlap },
                    { "intensity_factor", for_export ? std::exp2(r.exposure_offset) : 1.0f },
                    { "ev_mode", r.ev_mode == 1 ? "absolute" : "relative" },
                    { "tone", for_export && r.tone == 1 ? "print" : "screen" },
                    { "display_mode", for_export && r.display_mode == 1 ? "channel_br" : "normal" },
                    { "background",
                      for_export ? json{ r.background[0], r.background[1], r.background[2] } : json{ 0, 0, 0 } },
                    { "paper", for_export ? json{ r.paper[0], r.paper[1], r.paper[2] } : json{ 0, 0, 0 } },
                    { "globe_back_fade", for_export ? r.globe_back_fade : 0.0f },
                    { "view",
                      { { "azimuth", for_export ? r.azimuth : 0.0f },
                        { "elevation", for_export ? r.elevation : 0.0f },
                        { "roll", for_export ? EffectiveRollForLens(r.lens_type, r.roll) : 0.0f } } } };
  auto& grid = renderer["grid"];
  grid = { { "horizon", for_export ? state.show_horizon_line : true },
           { "horizon_label", for_export && state.show_horizon_label },
           { "label", for_export && state.show_grid_label },
           { "display_overlay", for_export },
           { "angular_dist", json::array() },
           { "view_dist", json::array() },
           { "elevation", json::array() },
           { "longitude", json::array() },
           { "markers", json::array() },
           { "markers_opacity", 0 },
           { "markers_radius_px", 0 },
           { "zenith_nadir",
             { { "enabled", false }, { "radius_px", 0 }, { "opacity", 0 }, { "color", { 0, 0, 0 } } } } };
  if (for_export) {
    grid["horizon_style"] = { { "width_px", state.horizon_width_px },
                              { "opacity", state.horizon_alpha },
                              { "color", { state.horizon_color[0], state.horizon_color[1], state.horizon_color[2] } } };
    const auto& sun = state.circles[AngularDistFamily::kSun];
    const auto& view = state.circles[AngularDistFamily::kView];
    grid["angular_dist_line"] = sun.line;
    grid["angular_dist_label"] = sun.label;
    grid["view_dist_line"] = view.line;
    grid["view_dist_label"] = view.label;
    grid["elevation_line"] = state.show_grid_line;
    grid["longitude_line"] = state.show_grid_line;
    for (const auto& spec : kCircleSpecs) {
      const auto& c = state.circles[spec.family];
      if (!c.line && !c.label)
        continue;
      const bool axis = spec.family == AngularDistFamily::kView;
      const bool named = !axis && spec.family != AngularDistFamily::kSun;
      FillGridLines(c.angles, c.color, c.alpha, c.width_px, grid[axis ? "view_dist" : "angular_dist"],
                    named ? spec.marker + 1 : 0, named ? int(c.line) | (int(c.label) << 1) : 0);
    }
    if (state.show_grid_line || state.show_grid_label) {
      const float step = ComputeGridStep(r.fov);
      const auto elevation = ComputeGridElevationAngles(step), longitude = ComputeGridLongitudeAngles(step);
      const auto family = elevation.size() > LUMICE_MAX_CONFIG_GRID_LINES ? GridOverflowInfo::Family::kElevation :
                          longitude.size() > LUMICE_MAX_CONFIG_GRID_LINES ? GridOverflowInfo::Family::kLongitude :
                                                                            GridOverflowInfo::Family::kNone;
      if (family != GridOverflowInfo::Family::kNone) {
        if (grid_overflow) {
          grid_overflow->family = family;
          grid_overflow->count =
              static_cast<int>(family == GridOverflowInfo::Family::kElevation ? elevation.size() : longitude.size());
        }
        return nullptr;
      }
      FillGridLines(elevation, state.grid_color, state.grid_alpha, state.grid_width_px, grid["elevation"]);
      FillGridLines(longitude, state.grid_color, state.grid_alpha, state.grid_width_px, grid["longitude"]);
    }
    const char* names[] = { "zenith", "nadir", "sun", "subsun", "anthelion", "antisolar" };
    for (int i = 0; i < kDocumentMarkerCount; ++i) {
      grid["markers"].push_back(
          { { "id", names[i] },
            { "enabled", state.markers[i].show },
            { "color", { state.markers[i].color[0], state.markers[i].color[1], state.markers[i].color[2] } } });
    }
    grid["markers_radius_px"] = state.markers_radius_px;
    grid["markers_opacity"] = state.markers_alpha;
  }
  root["render"].push_back(std::move(renderer));
  auto& light = root["scene"]["light_source"];
  if (state.use_lamp) {
    const auto& l = state.lamp;
    light = { { "type", "lamp" },
              { "altitude", l.altitude },
              { "azimuth", 0 },
              { "distance", l.distance },
              { "radius", l.radius },
              { "range", l.range },
              { "extinction", l.extinction_per_km / 1000.0f } };
    if (l.has_z_min)
      light["z_min"] = l.z_min;
    if (l.has_z_max)
      light["z_max"] = l.z_max;
    if (l.beam_enabled)
      light["beam"] = { { "half_angle", l.beam_half_angle }, { "tilt", l.beam_tilt }, { "azimuth", l.beam_azimuth } };
  } else {
    light = {
      { "type", "sun" }, { "altitude", state.sun.altitude }, { "azimuth", 0 }, { "diameter", state.sun.diameter }
    };
  }
  const auto& spectrum = ActiveSpectrum(state);
  light["spectrum"] = spectrum.spectrum_index >= 0 && spectrum.spectrum_index < kSpectrumCount ?
                          kSpectrumNames[spectrum.spectrum_index] :
                          "D65";
  if (spectrum.spectrum_index == kCustomSpectrumIndex && !spectrum.custom_spectrum.empty()) {
    light["spectrum"] = json::array();
    for (size_t i = 0; i < std::min(spectrum.custom_spectrum.size(), size_t(kSpectrumHardMax)); ++i)
      light["spectrum"].push_back({ { "wavelength", spectrum.custom_spectrum[i].wavelength },
                                    { "weight", spectrum.custom_spectrum[i].weight } });
  }
  root["scene"]["ray_num"] = state.sim.infinite ? json("infinite") : json(SimRayCount(state.sim));
  root["scene"]["max_hits"] = state.sim.max_hits;
  root["scene"]["ray_allocation"] = state.sim.ray_allocation_adaptive ? "adaptive" : "proportional";
  if (state.exclusive_colors) {
    root["raypath_color"] = ExclusiveColorsJson(state, for_export);
    for (size_t i = 0; i < root["scene"]["scattering"].size(); ++i)
      for (size_t k = 0; k < root["scene"]["scattering"][i]["entries"].size(); ++k) {
        const auto id = state.layers[i].entries[k].PopulationId();
        if (id)
          root["scene"]["scattering"][i]["entries"][k]["population"] = id;
      }
  } else if (!AddColorClasses(state, crystal_pool_to_core, root, color_overflow))
    return nullptr;
  LUMICE_Scene* result = nullptr;
  LUMICE_SceneDiagnostic diagnostic{};
  if (LUMICE_SceneFromJsonWithDiagnostic(root.dump().c_str(), &result, &diagnostic) != LUMICE_OK)
    GUI_LOG_WARNING("[FileIO] BuildScene: {}", diagnostic.message);
  return ScenePtr(result);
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
