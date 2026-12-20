#pragma once
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>

#include "presenter/scene_document.hpp"
namespace lumice::gui {
// Check the actual wire bindings on both save and load. Never repair a
// deleted population by dropping a condition or following its crystal.
inline bool ValidColorBindings(const nlohmann::json& layers, const nlohmann::json& colors) {
  if (!layers.is_array() || !colors.contains("assignment") || colors.at("assignment") != "exclusive" ||
      !colors.contains("classes") || !colors.at("classes").is_array())
    return false;
  auto population = [](const nlohmann::json& item) -> uint32_t {
    if (!item.contains("population"))
      return 0;
    const auto& value = item.at("population");
    return value.is_number_unsigned() && value <= UINT32_MAX ? value.get<uint32_t>() : 0;
  };
  std::set<uint32_t> named;
  for (const auto& layer : layers) {
    if (!layer.contains("entries") || !layer.at("entries").is_array())
      return false;
    for (const auto& entry : layer.at("entries")) {
      if (!entry.contains("population"))
        continue;
      const auto id = population(entry);
      if (!id || !named.insert(id).second)
        return false;
    }
  }
  for (const auto& rule : colors.at("classes")) {
    if (!rule.contains("created"))
      return false;
    if (rule.contains("population")) {
      if (rule.contains("match") || !named.count(population(rule)))
        return false;
    } else {
      if (!rule.contains("match") || !rule.at("match").is_array() || rule.at("match").empty())
        return false;
      for (const auto& ref : rule.at("match"))
        if (!named.count(population(ref)))
          return false;
    }
  }
  return true;
}

// Painter order for files/exports, physical slots for commits. Null rejects an unencodable predicate.
nlohmann::json ExclusiveColorsJson(const SceneDocument& state, bool display_order);
// Accept only engine-valid colors with unique nonzero creation IDs.
bool ReadExclusiveColors(SceneDocument& state, const nlohmann::json& colors);

// Restore authored IDs before EnsureEntityIds allocates missing local ones.
inline bool RestoreColorBindings(SceneDocument& state, const nlohmann::json& layers, const nlohmann::json& colors) {
  if (!ValidColorBindings(layers, colors) || layers.size() != state.layers.size())
    return false;
  for (size_t i = 0; i < state.layers.size(); ++i) {
    const auto& entries = layers.at(i).at("entries");
    if (entries.size() != state.layers[i].entries.size())
      return false;
    for (size_t k = 0; k < entries.size(); ++k)
      state.layers[i].entries[k].id = EntryId{ entries.at(k).value("population", uint32_t{ 0 }) };
  }
  return ReadExclusiveColors(state, colors);
}

inline constexpr int kEELenAbsoluteMax = 64;
// Lens type JSON names (shared by Core config and GuiState JSON), indexed by the GUI
// RenderConfig::lens_type value and mirroring core's own wire vocabulary verbatim (see
// config/render_config.hpp's NLOHMANN_JSON_SERIALIZE_ENUM for LensParam::LensType) — one word means
// one lens on both sides of the boundary, so a document this file writes is a document the CLI
// reads.
//
// The static_assert is the load-bearing part, not decoration: this table is indexed by an enum
// value whose range is kLensTypeCount, so a table shorter than that count is an out-of-bounds read
// on the writer's hottest path (every .lmc save, every Settings panel open, every personal-defaults
// save), not a missing feature. It once was, and the three lens types added last reached the combo
// without reaching this array.
inline const char* kLensTypeJsonNames[] = { "linear",
                                            "fisheye_equal_area",
                                            "fisheye_equidistant",
                                            "fisheye_stereographic",
                                            "dual_fisheye_equal_area",
                                            "dual_fisheye_equidistant",
                                            "dual_fisheye_stereographic",
                                            "rectangular",
                                            "fisheye_orthographic",
                                            "dual_fisheye_orthographic",
                                            "globe" };
static_assert(sizeof(kLensTypeJsonNames) / sizeof(kLensTypeJsonNames[0]) == kLensTypeCount,
              "kLensTypeJsonNames must match kLensTypeCount");

inline const char* kVisibleJsonNames[] = { "upper", "lower", "full" };
static_assert(sizeof(kVisibleJsonNames) / sizeof(kVisibleJsonNames[0]) == kVisibleCount,
              "kVisibleJsonNames must match kVisibleCount");
// EV-mode JSON names, indexed by GUI RenderConfig::ev_mode and mirroring core's own wire vocabulary
// ("relative"/"absolute", see config/render_config.hpp's NLOHMANN_JSON_SERIALIZE_ENUM). Strings
// rather than the raw int on BOTH the .lmc and the CLI-JSON path, so one word means one thing
// everywhere and a reader never has to ask which integer this file's 1 was.
inline const char* kEvModeJsonNames[] = { "relative", "absolute" };
static_assert(sizeof(kEvModeJsonNames) / sizeof(kEvModeJsonNames[0]) == kEvModeCount,
              "kEvModeJsonNames must match kEvModeCount");
// Tone JSON names, indexed by GUI RenderConfig::tone and mirroring core's own wire vocabulary
// ("screen"/"print", see config/render_config.hpp's hand-written RenderConfig::Tone codec). Strings
// on both paths for the same reason kEvModeJsonNames gives.
inline const char* kToneJsonNames[] = { "screen", "print" };
static_assert(sizeof(kToneJsonNames) / sizeof(kToneJsonNames[0]) == kToneCount, "kToneJsonNames must match kToneCount");
// Display-mode JSON names, indexed by GUI RenderConfig::display_mode and mirroring core's
// hand-written RenderConfig::DisplayMode codec ("normal"/"channel_br"). Strings on both paths for
// the same reason as the two tables above.
inline const char* kDisplayModeJsonNames[] = { "normal", "channel_br" };
static_assert(sizeof(kDisplayModeJsonNames) / sizeof(kDisplayModeJsonNames[0]) == kDisplayModeCount,
              "kDisplayModeJsonNames must match kDisplayModeCount");
inline const char* kAspectPresetJsonNames[] = { "free", "16:9", "3:2", "4:3", "1:1", "2:1", "match_background" };
static_assert(sizeof(kAspectPresetJsonNames) / sizeof(kAspectPresetJsonNames[0]) == kAspectPresetCount,
              "kAspectPresetJsonNames must match kAspectPresetCount");

nlohmann::json WlWeightArrayToJson(const std::vector<WlWeight>& spec);
std::vector<WlWeight> ParseWlWeightArray(const nlohmann::json& arr);
nlohmann::json SerializeCrystal(const CrystalConfig& c, int id);
nlohmann::json SerializeFilterForGui(const FilterConfig& f, int id);
std::optional<CrystalConfig> ParseCrystal(const nlohmann::json& j, const std::string& crystal_label);
void ParseCrystalIntoMap(const nlohmann::json& jc, std::map<int, CrystalConfig>& crystal_map);
nlohmann::json SerializeRendererForGui(const RenderConfig& r);
RenderConfig ParseRendererFromGuiJson(const nlohmann::json& jr);
AspectPreset AspectPresetFromString(const std::string& s);
int SpectrumFromString(const std::string& s);
std::optional<FilterConfig> ParseFilterFromGuiJson(const nlohmann::json& jf);
std::string MigrateAndCountRaypathComma(const std::string& text);
void ResetRaypathCommaMigrationCount();
int RaypathCommaMigrationCount();
const char* FilterActionToString(int action);
int LensTypeFromString(const std::string& s);
int EvModeFromString(const std::string& s);
int ToneFromString(const std::string& s);
int DisplayModeFromString(const std::string& s);
int VisibleFromString(const std::string& s);
int SimResolutionIndexFromValue(int value);
void AppendDocumentLoadNotice(const std::string& message);
}  // namespace lumice::gui
