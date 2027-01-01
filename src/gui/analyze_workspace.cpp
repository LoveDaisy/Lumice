#include "gui/analyze_workspace.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "IconsFontAwesome6.h"
#include "gui/analyze_region_wheel.hpp"
#include "gui/analyze_runtime.hpp"
#include "gui/app.hpp"
#include "gui/components/controls.hpp"
#include "gui/components/picture_input.hpp"
#include "gui/components/window_shell.hpp"
#include "gui/components/workspace_shell.hpp"
#include "gui/crystal_card.hpp"
#include "gui/export_fbo_renderer.hpp"
#include "gui/gui_logger.hpp"
#include "gui/inspector_overlay_commands.hpp"
#include "gui/panels.hpp"
#include "gui/panorama_viewport.hpp"
#include "gui/preview_coordinates.hpp"
#include "gui/ray_num_domain.hpp"
#include "gui/raypath_segments.hpp"
#include "gui/server_poller.hpp"
#include "gui/sim_state_rules.hpp"
#include "gui/theme.hpp"
#include "gui/toolbar_layout.hpp"
#include "gui/tooltip.hpp"
#include "gui/view_look_at.hpp"
#include "gui/views/path_inspector.hpp"
#include "include/lumice_render.h"
#include "presenter/entry_editor_presenter.hpp"
#include "util/sky_direction.hpp"

namespace lumice::gui {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDegreesPerRadian = 180.0 / kPi;
// About 0.08 degrees: comfortably beyond float noise from one unproject round trip.
constexpr double kConeCenterSameDirDot = 1.0 - 1e-6;
AnalyzeRuntime g_inspector;
float g_inspector_scale = 0;
components::PressCapture g_picture_press;
components::CardListState g_crystal_cards;
std::uint64_t g_analysis_generation = 0, g_path_discovery_generation = 0;
std::string g_path_key;
int g_path_symmetry = 0;
bool g_path_active = false, g_inspector_focus = false;
AnalyzeCanvasLayers g_canvas_layers;
bool g_arc_curves = true, g_main_picture_hovered = false;
presenter::SkyRasterLayer g_uploaded_raster;
bool g_raster_dirty = true;
bool g_path_scene_invalidated = false;
bool g_captured_inspector_requested = false;

struct LampInspectorBinding {
  std::optional<presenter::LampPathIdentity> identity;
  std::string origin, notice;
  bool bound = false, following = false, host_open = false;
  presenter::AnalysisListParameters parameters;
};
LampInspectorBinding g_lamp_inspector;

bool SceneMatches(const GuiState& state);
presenter::AnalysisDocumentValue DocumentValue(const SceneDocument& state);

void RevokeClosedLampFollow(const GuiState& state) {
  if (!state.analysis.inspector_open && g_lamp_inspector.host_open && g_lamp_inspector.following) {
    // Observe the close both at frame sync and immediately before a terminal read.
    g_lamp_inspector = {};
    g_captured_inspector_requested = false;
    g_inspector.Reset(true);
  }
}

bool SamePathReduction(const presenter::AnalysisListParameters& a, const presenter::AnalysisListParameters& b) {
  // Discovery ROI does not scope the Whole Sky frozen path sample or its distance query.
  return a.symmetry == b.symmetry;
}

void ClearCanvasPath(bool preserve_display_intent = false) {
  const bool was_active = g_path_active;
  g_path_active = false;
  if (!preserve_display_intent) {
    g_canvas_layers.show_path_density = false;
  }
  g_inspector.SetBandSumEnabled(false);
  if (g_inspector.Display().lamp_preview) {
    g_inspector.SetLampPreviewEnabled(false);
  }
  g_inspector.SetMainSkyOpen(false);
  g_preview.ClearPathRaster();
  g_uploaded_raster = {};
  g_raster_dirty = true;
  if (was_active && g_picture_press.action == "path") {
    // A path replacement withdraws only its own press; ROI and camera keep ownership.
    g_picture_press.suppressed = true;
    g_picture_press.action.clear();
  }
}

void RememberLampSelection(const GuiState& state) {
  if (!state.use_lamp || !state.analysis.capture) {
    return;
  }
  g_lamp_inspector.identity = state.analysis.list.SelectedLampIdentity(DocumentValue(state.analysis.capture->document));
  const auto* row = state.analysis.list.SelectedEntry();
  g_lamp_inspector.origin = row ? state.analysis.list.RowLabel(*row) : "Unknown path";
  if (const auto payload = state.analysis.list.Payload()) {
    g_lamp_inspector.origin += " | frozen result " + std::to_string(payload->info.snapshot_generation);
  }
  g_lamp_inspector.bound = true;
  g_lamp_inspector.host_open = state.analysis.inspector_open;
  g_lamp_inspector.following = false;
  g_lamp_inspector.notice.clear();
}

bool LampAnalysis(const GuiState& state) {
  return state.analysis.capture && state.analysis.capture->document.use_lamp;
}

presenter::InspectorLamp AnalysisLampInput(const LampConfig& source) {
  presenter::InspectorLamp lamp;
  lamp.ground = -source.eye_height;
  lamp.distance = source.distance;
  lamp.range = source.range > 0 ? source.range : std::numeric_limits<double>::infinity();
  lamp.low = source.has_z_min ? source.z_min : -std::numeric_limits<double>::infinity();
  lamp.high = source.has_z_max ? source.z_max : std::numeric_limits<double>::infinity();
  lamp.beam_enabled = source.beam_enabled;
  return lamp;
}

presenter::FrozenLampScene FrozenLampForSelection(const GuiState& state) {
  presenter::FrozenLampScene frozen;
  const auto chain = state.analysis.list.SelectedChain();
  const auto& payload = state.analysis.list.Payload();
  if (!LampAnalysis(state) || !payload || !chain || chain->chain.size() != 1 || chain->chain.front().faces.empty() ||
      chain->chain.front().faces.size() > LUMICE_QUERY_MAX_HITS) {
    return frozen;
  }
  const auto& capture = *state.analysis.capture;
  frozen.scene = capture.submitted_scene;
  frozen.capture_id = capture.epoch;
  frozen.discovery_generation = payload->info.snapshot_generation;
  frozen.crystal_id = chain->chain.front().crystal_id;
  frozen.physical_symmetry = chain->symmetry;
  frozen.roi.cone = capture.request.roi_mode == LUMICE_RAYPATH_ROI_CONE;
  std::copy_n(capture.request.cone_center, 3, frozen.roi.outgoing_center);
  frozen.roi.radius_rad = capture.request.cone_radius_rad;
  return frozen;
}

presenter::InspectorCapabilities AnalysisCapabilities(const GuiState& state) {
  presenter::InspectorInput input;
  if (LampAnalysis(state)) {
    input.lamp = AnalysisLampInput(state.analysis.capture->document.lamp);
  }
  return presenter::DeriveInspectorCapabilities(input, FrozenLampForSelection(state).scene != nullptr);
}

void CloseInvalidInspector(GuiState& state) {
  state.analysis.inspector_open = false;
  g_captured_inspector_requested = g_inspector_focus = false;
  g_inspector.Cancel();
  g_inspector.SetInspectorOpen(false);
}

}  // namespace

void SyncPathPreview(GuiState& state) {
  const bool lamp = LampAnalysis(state) && state.use_lamp;
  const bool lamp_host = lamp && state.analysis.inspector_open;
  const auto discovery_generation =
      lamp && state.analysis.list.Payload() ? state.analysis.list.Payload()->info.snapshot_generation : 0;
  if (state.analysis.capture && state.use_lamp != LampAnalysis(state)) {
    CloseInvalidInspector(state);
    g_lamp_inspector = {};
    if (g_path_active || g_inspector.Busy() || !g_inspector.Input().faces.empty()) {
      g_inspector.Reset();
    }
    state.analysis.list.Select(std::nullopt);
    ClearCanvasPath();
    return;
  }
  RevokeClosedLampFollow(state);
  g_lamp_inspector.host_open = state.analysis.inspector_open;
  if (g_lamp_inspector.following &&
      (!SamePathReduction(g_lamp_inspector.parameters, state.analysis.list.Parameters()) ||
       state.analysis.list.Selection())) {
    g_lamp_inspector.following = false;
    g_lamp_inspector.notice.clear();
  }
  if (!lamp && (!AnalysisCapabilities(state).HasInspectorPanes() || !state.analysis.list.Selection())) {
    state.analysis.inspector_open = false;
    if (g_captured_inspector_requested) {
      g_inspector.Cancel();
    }
    g_captured_inspector_requested = false;
    if (!SceneMatches(state)) {
      state.analysis.list.Select(std::nullopt);
    }
  }
  if (state.analysis_result.analyzed_scene && !SceneMatches(state)) {
    g_path_scene_invalidated = true;
  }
  g_inspector.SetInspectorOpen(lamp_host ? g_lamp_inspector.bound : state.analysis.inspector_open);
  if (lamp && g_lamp_inspector.following) {
    ClearCanvasPath(true);
    return;
  }
  const auto key = state.analysis.list.Selection().value_or("");
  const int symmetry = state.analysis.list.Parameters().symmetry;
  const bool changed = key != g_path_key || symmetry != g_path_symmetry ||
                       discovery_generation != g_path_discovery_generation ||
                       (lamp && g_lamp_inspector.bound && !state.analysis.list.Selection());
  if (g_path_scene_invalidated) {
    if (g_path_active && (!state.analysis.inspector_open || !g_inspector.Input().lamp)) {
      g_inspector.Cancel();
    }
    ClearCanvasPath(lamp);
    // Frozen inspection follows explicit row changes but never reinstates stale canvas ink.
    if (!changed) {
      return;
    }
  } else if (!changed) {
    return;
  }
  g_path_key = key;
  g_path_symmetry = symmetry;
  g_path_discovery_generation = discovery_generation;
  g_raster_dirty = true;
  if (g_picture_press.action == "path") {
    g_picture_press.suppressed = true;
    g_picture_press.action.clear();
  }
  std::string reason;
  const auto input = AnalysisInspectorInput(state, reason);
  if (input) {
    g_path_active = !g_path_scene_invalidated;
    g_inspector.Open(*input, g_analysis_generation, FrozenLampForSelection(state));
    RememberLampSelection(state);
    g_inspector.SetInspectorOpen(state.analysis.inspector_open);
    g_inspector.SetBandSumEnabled(g_path_active && g_canvas_layers.show_path_density);
    g_inspector.SetLampPreviewEnabled(g_path_active && g_canvas_layers.show_path_density && input->lamp.has_value());
  } else {
    ClearCanvasPath();
    if (lamp) {
      // An empty host keeps geometry/preferences, but no obsolete path or query owners.
      g_lamp_inspector.bound = false;
      g_lamp_inspector.identity.reset();
      g_lamp_inspector.origin.clear();
      if (g_lamp_inspector.notice.empty()) {
        g_lamp_inspector.notice = "No path selected. Select another AnalysisList row to inspect it.";
      }
      g_inspector.Reset(true);
      g_inspector.SetInspectorOpen(false);
    } else {
      CloseInvalidInspector(state);
    }
  }
}

namespace {

views::InspectorFrame PathFrame() {
  return { g_inspector.Model(),
           g_inspector.Input(),
           g_inspector.Snapshot(),
           g_inspector.Display(),
           g_inspector.Status(),
           g_inspector.MainViewBusy(),
           nullptr,
           g_inspector.Capabilities().has_distance_profile,
           g_inspector.ActivityLabel() };
}

const char* BandSumNotice() {
  const auto& raster = g_inspector.Snapshot().raster;
  const auto map = raster.map.View();
  if (map && map->pinned) {
    return "Path brightness is pinned; no raster is available. Inspect Path for details.";
  }
  if (map && map->truncated) {
    return "Path brightness is truncated; no raster is available. Inspect Path for details.";
  }
  if (raster.requested && raster.error != LUMICE_OK) {
    return "Path brightness is unavailable. Inspect Path for details.";
  }
  if (g_canvas_layers.show_path_density && !map) {
    return g_inspector.Busy() ? "Path brightness is pending." :
                                "Path brightness is unavailable. Inspect Path for details.";
  }
  return nullptr;
}

void SetDensityVisible(bool visible) {
  g_canvas_layers.show_path_density = visible;
  g_inspector.SetBandSumEnabled(visible);
  if (g_inspector.Input().lamp) {
    g_inspector.SetLampPreviewEnabled(visible);
  }
}

void DrawPathControls(bool quick_toggles) {
  if (AnalysisCapabilities(g_state).has_lamp_outline) {
    const char* reason = g_path_scene_invalidated ? "Scene changed. Run Analyze to refresh the Lamp Outline." :
                                                    "Select a single-crystal path first.";
    const auto lamp = inspector_overlays::Lamp(g_inspector.Display(), g_inspector.Model(), g_inspector.Input(),
                                               g_path_active, reason);
    const components::Command layers[]{
      { "mc", "MC Image", nullptr, true, nullptr, components::Command::Role::kToggle, g_canvas_layers.show_mc,
        "Show or hide the Monte Carlo image." },
      { "path", "MC Path Preview", nullptr, g_path_active && g_inspector.Capabilities().has_sky_raster, reason,
        components::Command::Role::kToggle, g_canvas_layers.show_path_density,
        "Independent single-layer CPU sample; not a full Render decomposition. 32 MiB capture / 16 MiB reduction." },
      lamp[0],
      lamp[1],
    };
    if (quick_toggles) {
      const components::Command toggles[]{
        { "mc", "MC Image", nullptr, true, nullptr, components::Command::Role::kToggle, g_canvas_layers.show_mc },
        { "path", "MC Path Preview", nullptr, g_path_active && g_inspector.Capabilities().has_sky_raster, reason,
          components::Command::Role::kToggle, g_canvas_layers.show_path_density },
      };
      if (const auto changed =
              components::DrawCommands("path_display", { toggles, std::size(toggles) },
                                       { true, ToolbarGroupButtonWidth({ "MC Image", "MC Path Preview" }) })) {
        if (*changed == "mc") {
          g_canvas_layers.show_mc = !g_canvas_layers.show_mc;
        } else if (*changed == "path") {
          SetDensityVisible(!g_canvas_layers.show_path_density);
        } else if (const auto edit = inspector_overlays::Edit(*changed, { toggles, std::size(toggles) })) {
          g_inspector.Apply(*edit);
        }
      }
      ImGui::SameLine();
    }
    if (const auto changed =
            components::DrawOverlayMenu("canvas_layers", { layers, std::size(layers) }, "Layers###canvas_layers")) {
      if (*changed == "mc") {
        g_canvas_layers.show_mc = !g_canvas_layers.show_mc;
      } else if (*changed == "path") {
        SetDensityVisible(!g_canvas_layers.show_path_density);
      } else if (const auto edit = inspector_overlays::Edit(*changed, { layers, std::size(layers) })) {
        g_inspector.Apply(*edit);
      }
    }
    if (g_canvas_layers.show_path_density) {
      ImGui::SameLine();
      const components::Command modes[]{
        { "fixed", "Fixed", nullptr, true, nullptr, components::Command::Role::kChoice,
          !g_inspector.Display().lamp_preview_auto,
          "Common full-distance peak for this path. Compare distance slices at the same brightness scale." },
        { "auto", "Auto", nullptr, true, nullptr, components::Command::Role::kChoice,
          g_inspector.Display().lamp_preview_auto,
          "Stretch the current distance slice to its own peak. Relative heatmap, not Render absolute brightness." },
      };
      if (const auto mode = components::DrawSelector(
              "lamp_brightness", g_inspector.Display().lamp_preview_auto ? "Auto" : "Fixed", { modes, 2 }, UiPx(65))) {
        InspectorEdit edit;
        edit.kind = InspectorEdit::Kind::kLampPreviewAuto;
        edit.enabled = *mode == 1;
        g_inspector.Apply(edit);
      }
    }
    InfoIcon("analyze_picture_gestures", "%s",
             "Read-only Lamp Outline: hover for observer distance in meters. Drag to orbit; wheel to zoom. "
             "Drag the Point marker or Alt/Option+click to move it. No Lamp sky path picking. "
             "MC Image is the original Render; MC Path Preview is an independent CPU path sample. "
             "Fixed compares all slices against this path's full-distance sky peak; Auto stretches each slice. "
             "Both are relative heatmaps, not Render absolute brightness.");
    return;
  }

  const char* reason = g_state.use_lamp || !AnalysisCapabilities(g_state).can_select_sky ?
                           "Lamp discovery has no Sun path overlays or selected-path resampling." :
                       g_path_scene_invalidated ? "Scene changed. Run Analyze to refresh the path preview." :
                                                  "Select an inspectable single-crystal path first.";
  const auto notice = g_path_active ? BandSumNotice() : nullptr;
  if (quick_toggles) {
    const components::Command toggles[]{
      { "mc", "MC", nullptr, true, nullptr, components::Command::Role::kToggle, g_canvas_layers.show_mc,
        "Show or hide the Monte Carlo image." },
      { "path", "Density", nullptr, g_path_active, reason, components::Command::Role::kToggle,
        g_canvas_layers.show_path_density, notice ? notice : "Show selected-path brightness on sky." },
    };
    const float slot_width = ToolbarGroupButtonWidth({ "MC", "Density" });
    if (const auto toggle = components::DrawCommands("path_display", { toggles, 2 }, { true, slot_width })) {
      if (*toggle == "mc") {
        g_canvas_layers.show_mc = !g_canvas_layers.show_mc;
      } else {
        SetDensityVisible(!g_canvas_layers.show_path_density);
      }
    }
    ImGui::SameLine();
  }
  const auto& display = g_inspector.Display();
  const auto grazing =
      inspector_overlays::Grazing(display, g_inspector.Model(), g_inspector.Input(), g_path_active, reason);
  const components::Command layers[]{
    { "mc", "MC Image", nullptr, true, nullptr, components::Command::Role::kToggle, g_canvas_layers.show_mc,
      "Show or hide the Monte Carlo image." },
    { "density", "Path Density", nullptr, g_path_active, reason, components::Command::Role::kToggle,
      g_canvas_layers.show_path_density, notice ? notice : "Show selected-path brightness on sky." },
    { "arcs", "Arc Curves", nullptr, g_path_active, reason, components::Command::Role::kToggle, g_arc_curves,
      "Show or hide raypath arc curves." },
    inspector_overlays::Describe(InspectorEdit::Kind::kBlur, display, g_inspector.Model(),
                                 "Show the one-sigma sky blur band.", g_path_active, reason),
    inspector_overlays::Describe(InspectorEdit::Kind::kChromatic, display, g_inspector.Model(),
                                 "Show red/blue position and TIR separation.", g_path_active, reason),
    inspector_overlays::Describe(InspectorEdit::Kind::kTirMarkers, display, g_inspector.Model(),
                                 "Show total internal reflection onset markers.", g_path_active, reason),
    inspector_overlays::Describe(InspectorEdit::Kind::kLayer, display, g_inspector.Model(),
                                 "Dashed critical-angle curves, by literal step and piece.", g_path_active, reason),
    inspector_overlays::Describe(InspectorEdit::Kind::kCorridorWalls, display, g_inspector.Model(),
                                 "Dotted geometric references only; never intercept a pick.", g_path_active, reason),
    grazing[0],
    grazing[1],
    inspector_overlays::Describe(InspectorEdit::Kind::kOpticalBounds, display, g_inspector.Model(),
                                 "Show optical bounds and closed radial critical rings.", g_path_active, reason),
  };
  if (const auto changed =
          components::DrawOverlayMenu("canvas_layers", { layers, std::size(layers) }, "Layers###canvas_layers")) {
    if (*changed == "mc") {
      g_canvas_layers.show_mc = !g_canvas_layers.show_mc;
    } else if (*changed == "density") {
      SetDensityVisible(!g_canvas_layers.show_path_density);
    } else if (*changed == "arcs") {
      g_arc_curves = !g_arc_curves;
    } else if (const auto edit = inspector_overlays::Edit(*changed, { layers, std::size(layers) })) {
      g_inspector.Apply(*edit);
    }
  }
  InfoIcon("analyze_picture_gestures", "%s",
           g_state.use_lamp || !AnalysisCapabilities(g_state).can_select_sky ?
               "Drag to orbit; wheel to zoom. Drag the Point marker or Alt/Option+click to move it. "
               "Lamp sky path picks and overlays are unavailable." :
               "Drag to orbit; wheel to zoom.\nClick an arc to pick a node, or empty sky for a 3D Fiber.\n"
               "Drag the Point marker or Alt/Option+click to move it.");
}


presenter::AnalysisDocumentValue DocumentValue(const SceneDocument& state) {
  presenter::AnalysisDocumentValue out;
  out.crystals.resize(static_cast<size_t>(state.crystals.NextKey()));
  for (const auto id : state.crystals.Keys()) {
    FillCrystalParam(state.crystals[id], &out.crystals[id.value]);
  }
  for (const auto& layer : state.layers) {
    std::vector<presenter::AnalysisDocumentEntry> entries;
    for (const auto& entry : layer.entries) {
      entries.push_back({ entry.crystal_id, entry.filter_id });
    }
    out.layers.push_back(std::move(entries));
    if (state.use_lamp) {
      break;
    }
  }
  out.filters.resize(static_cast<size_t>(state.filters.NextKey()));
  for (const auto id : state.filters.Keys()) {
    const auto& filter = state.filters[id];
    presenter::AnalysisFilterValue value;
    value.name = filter.name;
    value.action = filter.action;
    value.symmetry = (filter.sym_p ? 1 : 0) | (filter.sym_b ? 2 : 0) | (filter.sym_d ? 4 : 0);
    // Preserve the slot (including an inactive In filter), but deduplicate
    // Exclude against only the predicates that actually run.
    const bool solo = HasFilterSolo(filter.param);
    for (const auto& row : filter.param) {
      if (row.Active(solo)) {
        value.rows.push_back(row.text);
      }
    }
    out.filters[id.value] = std::move(value);
  }
  return out;
}

bool SceneMatches(const GuiState& state) {
  return state.analysis_result.analyzed_scene && state.analysis_result.analyzed_scene->Matches(state);
}

bool CaptureNeedsRefresh(const GuiState& state, const presenter::AnalysisListPayload& payload) {
  const auto& parameters = state.analysis.list.Parameters();
  const bool captured_point = payload.info.roi_mode == LUMICE_RAYPATH_ROI_CONE;
  bool roi_changed = captured_point != (parameters.region == presenter::AnalysisRegion::kPoint);
  if (captured_point && parameters.cone_center_valid) {
    double dot = 0;
    for (int i = 0; i < 3; ++i) {
      dot += static_cast<double>(parameters.cone_center[i]) * payload.analyzed_cone_center[i];
    }
    roi_changed = roi_changed || dot < kConeCenterSameDirDot;
  }
  return g_path_scene_invalidated || !SceneMatches(state) || roi_changed;
}

const char* ExcludeReason(const GuiState& state, const presenter::AnalysisDocumentValue& document) {
  if (!SceneMatches(state)) {
    return IsModified(state.sim_state) ?
               "The scene changed. Click Run in the top bar first, then Run Analyze before writing an exclusion." :
               "The scene changed. Run Analyze again before writing an exclusion.";
  }
  return presenter::AnalysisExcludeReason(state.analysis.list.ExcludeEligibility(document));
}

void DrawDiscoveryOptions(GuiState& state) {
  auto& list = state.analysis.list;
  if (list.Parameters().region == presenter::AnalysisRegion::kPoint) {
    float radius = list.Parameters().display_radius_deg;
    static_assert(slider_format::FormatIsFineEnough("%.3f", SliderScale::kLog, 0.25f, 15.0f),
                  "Radius format must resolve logarithmic slider steps");
    if (SliderWithInput("Radius", &radius, 0.25f, 15.0f, "%.3f deg", SliderScale::kLog)) {
      list.SetDisplayRadius(radius);
    }
    ImGui::TextWrapped("Drag the cone marker or Alt/Option+click the image to place it.");
  }
  float budget = list.Parameters().ray_num_millions;
  bool infinite = list.Parameters().infinite;
  if (Checkbox("Until stopped", &infinite)) {
    list.SetBudget(budget, infinite);
  }
  if (!infinite && SliderWithInput("Rays (M)", &budget, kRayNumMinMillions, kRayNumMaxMillions, kRayNumSliderFmt,
                                   kRayNumSliderScale)) {
    list.SetBudget(budget, false);
  }
}

void DrawAnalyzeToolbar(GuiState& state, float width) {
  auto& list = state.analysis.list;
  list.SeedBudget(state.sim.ray_num_millions, state.sim.infinite);
  // Seed once even without a preview texture; entering Point must be immediately usable.
  if (list.Parameters().region == presenter::AnalysisRegion::kPoint && !list.Parameters().cone_center_valid) {
    const auto view = PreviewAnnotationView(state, 512, 512);
    std::array<float, 3> direction{};
    int valid = 0;
    if (LUMICE_UnprojectPixel(&view, 256, 256, direction.data(), &valid) != LUMICE_OK || !valid) {
      double sun[3];
      AltAzToDir(static_cast<double>(ActiveLightAltitude(state)), 0.0, sun);
      std::copy(sun, sun + 3, direction.begin());
    }
    list.SetConeCenter(direction, true);
  }
  const bool busy = IsBackendBusy(state.sim_state, state.analysis_run_in_progress);
  const bool point = list.Parameters().region == presenter::AnalysisRegion::kPoint;
  const float spacing = ImGui::GetStyle().ItemSpacing.x;
  const float separator = UiPx(TopBarGroupGapPt(width / CurrentUiScale()));
  const float region_full = ToolbarGroupButtonWidth({ "Whole sky", "Point" });
  const float run_full = ToolbarGroupButtonWidth({ "Run Analyze", "Stop" });
  const bool lamp_controls = AnalysisCapabilities(state).has_lamp_outline;
  const float tail = separator + components::PopupMenuButtonWidth("Layers") + InfoIconAdvance() +
                     (lamp_controls ? UiPx(65) + spacing : 0);
  const float discovery_full = region_full * 2 + components::PopupMenuButtonWidth("Options") + run_full + spacing * 2;
  const float slot_width = lamp_controls ? ToolbarGroupButtonWidth({ "MC Image", "MC Path Preview" }) :
                                           ToolbarGroupButtonWidth({ "MC", "Density" });
  const float quick = 2 * slot_width + spacing * 2;
  const bool show_quick = width >= discovery_full + tail + quick;
  const bool full = width >= discovery_full + tail;
  const float run_width = full ? run_full : ToolbarGroupButtonWidth({ ICON_FA_PLAY, ICON_FA_STOP });
  const float options_width = components::PopupMenuButtonWidth(full ? "Options" : ICON_FA_SLIDERS);
  const bool full_region = width >= region_full * 2 + options_width + run_width + spacing * 2 + tail;
  const components::Command regions[]{
    { "whole", full_region ? "Whole sky" : "Sky", nullptr, true, nullptr, components::Command::Role::kChoice, !point,
      "Whole sky: analyze paths across the entire sky." },
    { "point", "Point", nullptr, true, nullptr, components::Command::Role::kChoice, point,
      "Point: analyze paths near a sky direction.\nDrag the marker on the image or Alt/Option+click to move it." },
  };
  const float region_width = full_region ? region_full : ToolbarGroupButtonWidth({ "Sky", "Point" });
  if (const auto action = components::DrawCommands("discovery_region", { regions, 2 }, { true, region_width })) {
    list.SetRegion(*action == "point" ? presenter::AnalysisRegion::kPoint : presenter::AnalysisRegion::kWholeSky);
    if (*action == "whole" && state.armed_mode.Is<AnalyzePointPick>()) {
      state.armed_mode.Disarm();
    }
  }
  ImGui::SameLine();
  components::DrawPopupMenu(
      "discovery_options", full ? "Options###discovery_options" : ICON_FA_SLIDERS "###discovery_options",
      [&] { DrawDiscoveryOptions(state); }, true, nullptr, "ROI radius and Analyze ray budget");
  ImGui::SameLine();
  const auto& parameters = list.Parameters();
  const auto blocker =
      WhyCannotRunAnalyze(g_server != nullptr, state.sim_state, state.analysis_run_in_progress,
                          parameters.region == presenter::AnalysisRegion::kPoint, parameters.cone_center_valid);
  const components::Command run{ busy ? "stop" : "run", busy ? "Stop" : "Run Analyze",
                                 busy ? ICON_FA_STOP : ICON_FA_PLAY, busy || blocker == AnalyzeBlocker::kNone,
                                 AnalyzeBlockerTooltip(blocker) };
  if (components::DrawCommands(
          "discovery_run", { &run, 1 },
          { full, run_width, busy ? components::CommandLayout::Tone::kStop : components::CommandLayout::Tone::kRun })) {
    if (busy) {
      DoStop();
    } else {
      DoAnalyze();
    }
  }
  components::DrawToolbarSeparator(width);
  DrawPathControls(show_quick);
}

void DrawCrystalList(GuiState& state) {
  g_thumbnail_cache.ProcessUpdateQueue(state, kMaxThumbnailUpdatesPerFrame);
  const auto pick_source_at_entry = state.LinkSource();
  state.EnsureEntityIds();
  size_t card_count = 0;
  for (const auto& layer : state.layers) {
    card_count += layer.entries.size();
  }
  const float content_height = card_count * (UiPx(64) + ImGui::GetStyle().ItemSpacing.y) +
                               state.layers.size() * (ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.y);
  ImGui::BeginChild("##scene_crystal_scroll", { 0, std::min(UiPx(252), content_height) }, ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoBackground);
  for (size_t ly = 0; ly < state.layers.size(); ++ly) {
    const auto& layer = state.layers[ly];
    const bool editable = ScatteringLayerEditable(state, static_cast<int>(ly));
    if (!editable) {
      ImGui::TextDisabled("Layer %d (inactive for Lamp)", static_cast<int>(ly + 1));
    } else if (ly + 1 == state.layers.size() && IsProbZero(layer.probability)) {
      ImGui::TextDisabled("Layer %d", static_cast<int>(ly + 1));
    } else {
      ImGui::TextDisabled("Layer %d · Prob %.2f", static_cast<int>(ly + 1), layer.probability);
    }
    std::vector<CrystalCard> models;
    for (const auto& entry : layer.entries) {
      models.push_back(DescribeCrystalCard(state, entry));
    }
    std::vector<components::Card> cards;
    for (const auto& model : models) {
      cards.push_back(model.Record());
    }
    components::CardListSpec spec;
    spec.disabled_reason =
        editable ? nullptr : "Lamp uses only the first scattering layer. Switch to Sun to edit this layer.";
    for (auto& card : cards) {
      card.selectable = editable;
    }
    spec.select_on_press = state.LinkSource().has_value();
    if (state.LinkSource()) {
      for (auto& card : cards) {
        const auto position = state.Locate(EntryId{ card.id });
        card.selectable = editable && PickLinkRowStateFor(state, position.layer_idx, position.entry_idx) ==
                                          PickLinkRowState::kValidTarget;
      }
    }
    spec.thumbnail_width = 52;
    spec.height = 64;
    ConfigureCrystalCardRelations(state, spec);
    spec.thumbnail = [&](const components::Card& card, components::CanvasRect rect) {
      DrawCrystalCardThumbnail(state, card, rect);
    };
    const auto layer_key = std::to_string(layer.id.value);
    ImGui::PushID(layer_key.c_str());
    const auto edit = components::DrawCardList("scene_crystals", { cards.data(), cards.size() }, spec, g_crystal_cards);
    ImGui::PopID();
    if (edit.selected) {
      const auto p = state.Locate(EntryId{ *edit.selected });
      if (state.LinkSource()) {
        CompletePickLinkAtRow(state, p.layer_idx, p.entry_idx);
      } else {
        RequestEntryCardEdit(p.layer_idx, p.entry_idx);
      }
    }
  }
  ImGui::EndChild();
  ProcessEditRequest(state);
  ReopenEditorOnPickCompletion(state, pick_source_at_entry);
}

void DrawAnalysisList(GuiState& state) {
  auto& session = state.analysis;
  auto& list = session.list;
  list.RefreshEntries(g_server);
  ImGui::TextUnformatted("AnalysisList");
  InfoIcon("analysis_measure", "%s\n%s",
           "E % and Cum. % show energy shares and cumulative shares of the captured sky region. "
           "+/- % is relative Monte Carlo counting uncertainty; (-x) is the bounded-record takeover fraction.",
           LampAnalysis(state) ?
               "Lamp: independent CPU discovery, first scattering layer. Render picture retained. "
               "Coverage differs from Render: direct integration is bypassed. Zero hits do not prove zero light. "
               "Discovery uses ordinary chain tracing; selected-path MC is a separate on-demand sample, "
               "not a full Render decomposition (32 MiB capture / 16 MiB reduction). No Sun Inspector. "
               "+/- is a counting heuristic, not a confidence interval for weighted, correlated root events. "
               "P/B/D groups physical members; filters use label equivalence. "
               "Only first-layer entries contribute; entries sharing a crystal are aggregated, not separated. "
               "Discovery retains no distance/placement samples. Radius, beam, medium and spectrum are frozen at "
               "submission. "
               "Select for Lamp Outline; double-click a frozen single-crystal row for Distance Profile." :
               "Click a raypath to preview on sky; double-click to open Path Inspector.");
  // All asynchronous and selection-dependent prose lives below the table. Its fixed
  // viewport keeps both row origins and the scrollable table extent stable.
  const auto draw_status = [&] {
    if (const auto captured = list.Payload(); captured && CaptureNeedsRefresh(state, *captured)) {
      components::DrawWorkspaceWarning(
          IsModified(state.sim_state) ?
              "Scene or ROI changed. Click Run in the top bar first, then Run Analyze to refresh this captured table." :
              "Scene or ROI changed. Run Analyze to refresh this captured table.");
    }
    if (LampAnalysis(state) && g_path_active) {
      ImGui::TextWrapped("%s", g_inspector.LampPreviewStatus().c_str());
      ImGui::TextWrapped("%s", g_inspector.LampGeometryStatus().c_str());
      const bool preview_busy = g_inspector.SelectedLampBusy() || g_inspector.LampQueryBusy();
      if (preview_busy || g_inspector.Cancelled() || g_inspector.LampPreviewCancelled()) {
        components::Command action{ preview_busy ? "cancel_lamp_preview" : "retry_lamp_preview",
                                    preview_busy ? "Stop MC sample" : "Retry MC sample" };
        action.tone = preview_busy ? components::CommandLayout::Tone::kStop : components::CommandLayout::Tone::kDefault;
        if (const auto command = components::DrawCommands("lamp_preview_actions", { &action, 1 })) {
          if (*command == "cancel_lamp_preview") {
            g_inspector.CancelLampPreview();
          } else {
            if (g_inspector.Cancelled()) {
              g_inspector.Apply({ InspectorEdit::Kind::kRetry });
            }
            if (state.analysis.inspector_open) {
              g_inspector.RetryLampSample();
            } else {
              g_inspector.SetLampPreviewEnabled(true);
            }
          }
        }
      }
    }
    if (state.analysis.capture && !LampAnalysis(state) && state.use_lamp) {
      ImGui::TextWrapped("Captured source: Sun. The live source is Lamp; Run then Run Analyze to replace this table.");
    }
    ImGui::TextWrapped("%s", list.RunStatusText());
    if (!session.message.empty()) {
      ImGui::TextWrapped("%s", session.message.c_str());
    }
    const auto payload = list.Payload();
    if (payload && payload->entries_symmetry != list.Parameters().symmetry) {
      ImGui::TextWrapped("Symmetry reread unavailable; the table and CSV retain the last successful reduction.");
    }
    if (LampAnalysis(state) && payload && payload->entries.empty() && payload->info.other_count == 0) {
      ImGui::TextWrapped("No paths recorded in this region; this is not evidence of physically zero light.");
    }
    ImGui::TextWrapped("%s", session.summary.c_str());
  };
  std::string reason;
  const bool inspectable =
      AnalysisCapabilities(state).HasInspectorPanes() && AnalysisInspectorInput(state, reason).has_value();
  if (!AnalysisCapabilities(state).HasInspectorPanes()) {
    reason = "Select a frozen single-crystal row for Distance Profile; analytic panes remain Sun-only.";
  }
  const auto document = DocumentValue(state);
  const char* exclude_reason = ExcludeReason(state, document);
  const bool busy = g_inspector.Busy();
  components::Command actions[]{
    { "inspect", "Inspect Path", nullptr, inspectable, reason.c_str() },
    { "clear", busy ? "Stop" : "Clear", nullptr, busy || list.Selection().has_value() || g_lamp_inspector.following,
      "No raypath selected." },
    { "exclude", "Exclude", nullptr, *exclude_reason == '\0', exclude_reason },
  };
  actions[0].notice = LampAnalysis(state) ? "Open Path Inspector for Distance Profile and Text Information." :
                                            "Open Path Inspector for curves, 3D crystal, and u-Sphere.";
  actions[1].notice = busy ? "Stop current path calculation." : "Clear selection and path overlays.";
  actions[2].notice = "Exclude this raypath from the scene filter.";
  actions[1].tone = busy ? components::CommandLayout::Tone::kStop : components::CommandLayout::Tone::kDefault;
  actions[1].slot_width = ToolbarGroupButtonWidth({ "Clear", "Stop" });
  if (const auto action = components::DrawCommands("analysis_actions", { actions, 3 })) {
    if (*action == "inspect") {
      OpenAnalysisInspector(state);
    } else if (*action == "clear" && busy) {
      g_inspector.Cancel();
    } else if (*action == "clear") {
      list.Select(std::nullopt);
      g_lamp_inspector.following = false;
      g_lamp_inspector.notice.clear();
      session.scroll_to.reset();
      SyncPathPreview(state);
    } else {
      ExcludeAnalysisSelection(state);
    }
  }
  std::uint8_t symmetry = list.Parameters().symmetry;
  const char* labels[]{ "P", "B", "D" };
  const char* symmetry_help[]{ "P: Prism rotational symmetry", "B: Basal (up/down) mirror symmetry",
                               "D: Vertical (left/right) mirror symmetry" };
  for (int bit = 0; bit < 3; ++bit) {
    if (bit) {
      ImGui::SameLine();
    }
    bool checked = (symmetry & (1 << bit)) != 0;
    if (Checkbox(labels[bit], &checked)) {
      symmetry ^= (1 << bit);
      list.SetReadSymmetry(symmetry);
      list.RefreshEntries(g_server);
    }
    components::ItemTooltip(symmetry_help[bit]);
  }
  ImGui::SameLine();
  const components::Command export_action[]{
    { "csv", "Export CSV", nullptr, list.Payload() != nullptr, "Run Analyze to capture a raypath table.",
      components::Command::Role::kAction, false, "Export raypath table to CSV." }
  };
  if (components::DrawCommands("analysis_export", { export_action, 1 })) {
    const auto path = ShowExportCsvDialog();
    if (!path.empty()) {
      const bool exported = ExportAnalysisResultsCsv(path, list.Csv("current session"));
      session.message = exported ? "CSV exported." : "CSV export failed. Check the destination.";
      if (!exported) {
        GUI_LOG_WARNING("[Analyze] CSV export failed: {}", path.string());
      }
    }
  }
  const auto search = components::DrawSearchField("analysis_search", session.search.data(), session.search.size(),
                                                  ImGui::GetContentRegionAvail().x);
  // Symmetry edits above can replace the payload and its display order in this frame.
  const auto payload = list.Payload();
  if (!payload) {
    draw_status();
    if (list.RunStatus() == presenter::AnalysisRunStatus::kNotStarted) {
      ImGui::TextWrapped("No analysis yet. Choose a region and press Run Analyze.");
    }
    return;
  }
  const bool captured_point = payload->info.roi_mode == LUMICE_RAYPATH_ROI_CONE;
  ImGui::Text("Captured: %s | %s", captured_point ? "Point" : "Whole sky",
              SymmetryBitsLabel(payload->entries_symmetry).c_str());
  ImGui::SameLine();
  InfoIcon("capture_provenance",
           "Frozen result %llu. Captured outgoing center (%.5f, %.5f, %.5f), radius %.3f deg. "
           "Display radius sums recorded rings about that captured center, not a moved marker. "
           "The selected Lamp Inspector and path preview cover Whole Sky.",
           payload->info.snapshot_generation, payload->analyzed_cone_center[0], payload->analyzed_cone_center[1],
           payload->analyzed_cone_center[2], payload->info.cone_radius_rad * kDegreesPerRadian);

  const std::string query = session.search.data();
  const bool filtering = !query.empty();
  const auto matches = [&](const LUMICE_RaypathHistogramEntry& entry) { return list.MatchesSearch(entry, query); };
  size_t total = 0, matched = 0;
  for (int i : list.Display().display_order) {
    if (!(list.Display().display_energy[i] > 0)) {
      continue;
    }
    ++total;
    if (!filtering || matches(payload->entries[i])) {
      if (search.find_next && matched == 0) {
        list.Select(std::string(payload->entries[i].display));
        session.scroll_to = payload->entries[i].display;
      }
      ++matched;
    }
  }
  if (filtering) {
    ImGui::Text("%zu / %zu matches", matched, total);
  }
  const std::string summary_key = std::to_string(payload->info.snapshot_generation) + ":" +
                                  std::to_string(payload->entries_symmetry) + ":" + list.Selection().value_or("");
  if (summary_key != session.summary_key) {
    session.summary = AnalysisSelectionSummary(state);
    session.summary_key = summary_key;
  }
  const float status_h = (ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.y) * 7;
  const float table_h = std::max(1.0f, ImGui::GetContentRegionAvail().y - status_h - ImGui::GetStyle().ItemSpacing.y);
  const auto& display = list.Display();
  float error_width = ImGui::CalcTextSize("+/- %").x;
  for (size_t i = 0; i < payload->entries.size(); ++i) {
    if (display.display_energy[i] > 0) {
      error_width =
          std::max(error_width, ImGui::CalcTextSize(RaypathAnalysisUncertainty(payload->entries[i]).c_str()).x);
    }
  }
  const components::Column columns[]{
    { "path", "Raypath", ImGuiTableColumnFlags_WidthStretch },
    { "share", "E %", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("100.000").x / CurrentUiScale(), 1 },
    { "sum", "Cum. %", ImGuiTableColumnFlags_WidthFixed,
      std::max(ImGui::CalcTextSize("100.000").x, ImGui::CalcTextSize("Cum. %").x) / CurrentUiScale(), 1 },
    { "error", "+/- %", ImGuiTableColumnFlags_WidthFixed, error_width / CurrentUiScale(), 1 },
  };
  components::DrawRecords(
      "analysis_records", { columns, 4 }, { true, table_h / CurrentUiScale() }, [&](components::RowCells& rows) {
        for (size_t r = 0; r < display.display_order.size(); ++r) {
          const int i = display.display_order[r];
          const auto& entry = payload->entries[i];
          if (!(display.display_energy[i] > 0) || (filtering && !matches(entry))) {
            continue;
          }
          const auto label = list.RowLabel(entry);
          const bool scroll = session.scroll_to && *session.scroll_to == entry.display;
          rows.Row(
              entry.display,
              [&](components::RowCells& row) {
                bool activated = false;
                if (row.Select("path", label.c_str(), list.Selection() && *list.Selection() == entry.display,
                               &activated,
                               !AnalysisCapabilities(state).HasInspectorPanes() ?
                                   "Select for Lamp Outline; a frozen single-crystal row enables Distance Profile." :
                                   "Click to preview on sky; double-click to open Path Inspector.")) {
                  list.Select(std::string(entry.display));
                  if (activated) {
                    OpenAnalysisInspector(state);
                  }
                }
                char number[64];
                std::snprintf(number, sizeof(number), "%.3f",
                              display.display_total > 0 ? display.display_energy[i] / display.display_total * 100 : 0);
                row.Text("share", number);
                std::snprintf(number, sizeof(number), "%.3f", display.display_cumulative_pct[r]);
                row.Text("sum", number);
                row.Text("error", RaypathAnalysisUncertainty(entry).c_str());
              },
              scroll);
        }
        if (filtering && matched == 0) {
          rows.Row("no_matches", [&](components::RowCells& row) {
            row.Cell("path", [] { ImGui::TextWrapped("No matching raypaths."); });
          });
        }
        if (!filtering && (payload->info.other_energy > 0 || payload->info.other_count > 0)) {
          rows.Row("other", [&](components::RowCells& row) {
            row.Text("path", kRaypathAnalysisOtherRowLabel);
            char number[64];
            std::snprintf(number, sizeof(number), "%.3f", list.OtherPct());
            row.Text("share", number);
            row.Text("sum", display.display_total > 0 ? "100.000" : "0.000");
          });
        }
      });
  session.scroll_to.reset();
  if (ImGui::BeginChild("analysis_status", ImVec2(0, status_h))) {
    draw_status();
  }
  ImGui::EndChild();
}

void DrawRoi(const LUMICE_AnnotationView& view, const components::CanvasRect& rect, float sx, float sy) {
  const auto& p = g_state.analysis.list.Parameters();
  if (p.region != presenter::AnalysisRegion::kPoint || !p.cone_center_valid) {
    return;
  }
  auto* draw = ImGui::GetWindowDrawList();
  const auto color = ImGui::GetColorU32(AccentColor());
  float x = 0, y = 0;
  int valid = 0;
  if (LUMICE_ProjectDirection(&view, p.cone_center.data(), &x, &y, &valid) == LUMICE_OK && valid) {
    draw->AddCircleFilled({ rect.min.x + x / sx, rect.min.y + y / sy }, UiPx(4), color);
  }
  // Project the actual small circle, not a local pixel-radius approximation. Split at
  // projection discontinuities; this ink never changes the requested sky direction.
  const auto& n = p.cone_center;
  const std::array<double, 3> seed =
      std::abs(n[2]) < 0.9 ? std::array<double, 3>{ 0, 0, 1 } : std::array<double, 3>{ 1, 0, 0 };
  std::array<double, 3> u{ n[1] * seed[2] - n[2] * seed[1], n[2] * seed[0] - n[0] * seed[2],
                           n[0] * seed[1] - n[1] * seed[0] };
  const double norm = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
  if (norm < 1e-6) {
    return;
  }
  for (double& value : u) {
    value /= norm;
  }
  const std::array<double, 3> v{ n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0] };
  const auto request = g_state.analysis.list.BuildRequest();
  const auto payload = g_state.analysis.list.Payload();
  const bool captured_cone =
      payload && payload->info.roi_mode == LUMICE_RAYPATH_ROI_CONE && payload->info.cone_ring_count > 0;
  const int count = captured_cone ? payload->info.cone_ring_count : request.cone_ring_count;
  const double full_radius = captured_cone ? payload->info.cone_radius_rad : request.cone_radius_rad;
  if (count <= 0) {
    return;
  }
  const int rings = RingsWithinRadius(p.display_radius_deg, static_cast<float>(full_radius * kDegreesPerRadian), count);
  const double radius = full_radius * rings / count;
  std::optional<ImVec2> previous;
  for (int i = 0; i <= 128; ++i) {
    const double angle = i * 2 * kPi / 128;
    float direction[3];
    for (int c = 0; c < 3; ++c) {
      direction[c] = static_cast<float>(std::cos(radius) * n[c] +
                                        std::sin(radius) * (std::cos(angle) * u[c] + std::sin(angle) * v[c]));
    }
    valid = 0;
    if (LUMICE_ProjectDirection(&view, direction, &x, &y, &valid) != LUMICE_OK || !valid) {
      previous.reset();
      continue;
    }
    const ImVec2 next{ rect.min.x + x / sx, rect.min.y + y / sy };
    if (previous && std::abs(next.x - previous->x) < (rect.max.x - rect.min.x) / 2 &&
        std::abs(next.y - previous->y) < (rect.max.y - rect.min.y) / 2) {
      draw->AddLine(*previous, next, color, UiPx(1.5f));
    }
    previous = next;
  }
}

void UploadPathRaster() {
  const auto layer = g_path_scene_invalidated ? presenter::SkyRasterLayer{} : g_inspector.PathRaster();
  if (g_raster_dirty || layer != g_uploaded_raster) {
    g_preview.ClearPathRaster();
    if (layer.Valid()) {
      g_preview.SetPathRaster(layer);
    }
    g_uploaded_raster = layer;
    g_raster_dirty = false;
  }
}

void DrawInspectorSky(const views::InspectorFrame& frame, components::CanvasRect rect, components::PressCapture& press,
                      views::InspectorEdits& edits) {
  UpdateLockedLookAt(g_state);
  ClampRendererViewInvariants(g_state.renderer);
  const auto size = ImVec2(rect.max.x - rect.min.x, rect.max.y - rect.min.y);
  const auto scale = InspectorSkyFramebufferScale();
  const int width = std::max(1, static_cast<int>(std::lround(size.x * scale.x)));
  const int height = std::max(1, static_cast<int>(std::lround(size.y * scale.y)));
  const float sx = width / size.x, sy = height / size.y;
  const bool can_orbit = !LensIsFullSky(g_state.renderer.lens_type);
  const auto input = components::RoutePictureInput(rect, std::nullopt, false, false, false, can_orbit, press, true);
  // The shared router releases its owner when unhovered; keep the earlier main host's live claim.
  if (!input.hovered && g_main_picture_hovered) {
    AnalyzeRegionWheelClaim(true, MainPictureWheelOwnerId());
  }
  if (input.event.action == "path" && press.moved && can_orbit && input.event.phase == components::CanvasPhase::kHeld) {
    ApplyCameraOrbitDrag(g_state, input.event.delta, width, height);
  } else if (input.event.phase == components::CanvasPhase::kWheel) {
    ApplyCameraWheelZoom(g_state, input.event.wheel);
  }
  UploadPathRaster();
  PreviewParams params;
  std::vector<CurveLabelSet> labels;
  static AnnotationAnchors anchors;
  PreviewPictureTarget target;
  target.canvas_w_pt = size.x;
  target.canvas_h_pt = size.y;
  target.vp_w_px = width;
  target.vp_h_px = height;
  AssemblePreviewPictureParams(g_state, params, labels, target, anchors);
  const auto texture = RenderInspectorSkyTexture(g_preview, params, width, height);
  if (texture) {
    ImGui::GetWindowDrawList()->AddImage(static_cast<ImTextureID>(texture), rect.min, rect.max, ImVec2(0, 1),
                                         ImVec2(1, 0));
  } else {
    ImGui::TextDisabled("Sky Map render target unavailable.");
  }
  const auto view = PreviewAnnotationView(g_state, width, height);
  views::DrawAnalyzeSky(frame, view, rect, sx, sy, { input.path_pick, input.cursor, input.hovered }, edits);
}

void DrawMainPicture(GLFWwindow* window) {
  ReconcilePicturePickModes();
  UpdateLockedLookAt(g_state);
  ClampRendererViewInvariants(g_state.renderer);
  const auto min = ImGui::GetCursorScreenPos();
  const auto size = ImGui::GetContentRegionAvail();
  if ((!g_preview.HasTexture() && !g_path_active) || size.x <= 0 || size.y <= 0) {
    g_picture_press.suppressed = g_picture_press.suppressed || !g_picture_press.action.empty();
    g_picture_press.action.clear();
    ImGui::TextWrapped(
        "No MC image yet. Use Run in the top bar to render the scene, then Run Analyze to discover paths.");
    return;
  }
  int fb_w = 0, fb_h = 0;
  glfwGetFramebufferSize(window, &fb_w, &fb_h);
  int window_w = 0, window_h = 0;
  glfwGetWindowSize(window, &window_w, &window_h);
  const auto origin = components::PictureViewportOrigin();
  const auto gl =
      PanoramaChildRectToGlViewport({ min.x, min.y, size.x, size.y }, { origin.x, origin.y },
                                    { static_cast<float>(window_w), static_cast<float>(window_h), fb_w, fb_h });
  g_panorama_vp.active = true;
  g_panorama_vp.vp_x = gl.vp_x;
  g_panorama_vp.vp_y = gl.vp_y;
  g_panorama_vp.vp_w = gl.vp_w;
  g_panorama_vp.vp_h = gl.vp_h;
  g_panorama_vp.dpi_scale_x = gl.dpi_scale_x;
  g_panorama_vp.dpi_scale_y = gl.dpi_scale_y;
  PreviewPictureTarget target;
  target.canvas_w_pt = size.x;
  target.canvas_h_pt = size.y;
  target.vp_w_px = gl.vp_w;
  target.vp_h_px = gl.vp_h;
  AssemblePreviewPictureParams(g_state, g_panorama_vp.params, g_panorama_vp.curve_labels, target,
                               g_panorama_vp.anchors);
  const components::CanvasRect rect{ min, { min.x + size.x, min.y + size.y } };
  const bool point = g_state.analysis.list.Parameters().region == presenter::AnalysisRegion::kPoint;
  const auto view = PreviewAnnotationView(g_state, gl.vp_w, gl.vp_h);
  auto pick_cone = [&](ImVec2 position) {
    const auto pixel = PreviewPointToCanvasPixel(position.x - min.x, position.y - min.y, gl.dpi_scale_x, gl.dpi_scale_y,
                                                 gl.vp_w, gl.vp_h);
    std::array<float, 3> direction{};
    int valid = 0;
    if (pixel && LUMICE_UnprojectPixel(&view, pixel->px, pixel->py, direction.data(), &valid) == LUMICE_OK && valid) {
      g_state.analysis.list.SetConeCenter(direction, true);
    }
  };
  if (point && !g_state.analysis.list.Parameters().cone_center_valid) {
    pick_cone({ min.x + size.x / 2, min.y + size.y / 2 });
  }
  std::optional<ImVec2> marker;
  const auto& parameters = g_state.analysis.list.Parameters();
  float x = 0, y = 0;
  int valid = 0;
  if (point && parameters.cone_center_valid &&
      LUMICE_ProjectDirection(&view, parameters.cone_center.data(), &x, &y, &valid) == LUMICE_OK && valid) {
    marker = ImVec2(min.x + x / gl.dpi_scale_x, min.y + y / gl.dpi_scale_y);
  }
  if (g_path_active) {
    UploadPathRaster();
  }
  auto& mode = g_state.armed_mode;
  // ROI is a persistent selection; the slot owns only an admitted Point press. Losing
  // that ownership (Escape or replacement) cancels the press until release, not the ROI.
  const bool point_press = g_picture_press.action == "marker" || g_picture_press.action == "direct";
  if (point_press && (!point || !mode.Is<AnalyzePointPick>())) {
    g_picture_press.suppressed = true;
    g_picture_press.action.clear();
  }
  const auto input =
      components::RoutePictureInput(rect, marker, point, PictureCameraGesturesLocked(g_state),
                                    mode.Is<AngularDistPick>(), !LensIsFullSky(g_state.renderer.lens_type),
                                    g_picture_press, g_path_active && g_inspector.Capabilities().can_select_sky);
  g_main_picture_hovered = input.hovered;
  const auto& event = input.event;
  if ((event.action == "direct" || event.action == "marker") && event.phase == components::CanvasPhase::kPress) {
    mode.Arm(AnalyzePointPick{});
  } else if (mode.Is<AnalyzePointPick>() && g_picture_press.action.empty()) {
    mode.Disarm();
  }
  if ((event.action == "direct" && event.phase == components::CanvasPhase::kPress) ||
      (event.action == "marker" && event.phase == components::CanvasPhase::kHeld)) {
    pick_cone(event.position);
  } else if ((event.action == "orbit" ||
              (event.action == "path" && g_picture_press.moved && !LensIsFullSky(g_state.renderer.lens_type))) &&
             event.phase == components::CanvasPhase::kHeld) {
    ApplyCameraOrbitDrag(g_state, event.delta, gl.vp_w, gl.vp_h);
  } else if (event.phase == components::CanvasPhase::kWheel) {
    ApplyCameraWheelZoom(g_state, event.wheel);
  }
  if (input.angular_pick_hover) {
    ApplyAngularDistPickGesture(g_state, g_panorama_vp.params, ImVec2(input.cursor.x - min.x, input.cursor.y - min.y),
                                gl.dpi_scale_x, gl.dpi_scale_y, gl.vp_w, gl.vp_h,
                                event.action == "explicit" && event.phase == components::CanvasPhase::kPress,
                                event.action == "explicit_cancel" && event.phase == components::CanvasPhase::kPress);
  }
  if (g_path_active) {
    views::InspectorEdits edits;
    views::DrawAnalyzeSky(PathFrame(), view, rect, gl.dpi_scale_x, gl.dpi_scale_y,
                          { input.path_pick && g_inspector.Capabilities().can_select_sky, input.cursor, input.hovered },
                          edits, g_arc_curves);
    for (const auto& edit : edits) {
      g_inspector.Apply(edit);
    }
  }
  DrawRoi(view, rect, gl.dpi_scale_x, gl.dpi_scale_y);
}
}  // namespace

AnalyzeRuntime& WorkspaceInspector() {
  return g_inspector;
}
AnalyzeCanvasLayers AnalyzeMainCanvasLayers() {
  if (g_state.workspace.mode != GuiState::WorkspaceMode::kAnalyze) {
    return {};
  }
  return { g_canvas_layers.show_mc, g_path_active && g_canvas_layers.show_path_density };
}
bool AnalysisPathPreviewActive() {
  return g_path_active;
}
void ResetAnalyzeWorkspace(bool revert) {
  g_lamp_inspector = {};
  g_crystal_cards = {};
  g_path_key.clear();
  g_path_symmetry = 0;
  g_path_discovery_generation = 0;
  g_path_active = g_inspector_focus = g_captured_inspector_requested = false;
  g_canvas_layers = {};
  g_arc_curves = true;
  g_uploaded_raster = {};
  g_raster_dirty = true;
  g_preview.ClearPathRaster();
  if (!revert) {
    g_path_scene_invalidated = false;
  }
  if (revert) {
    g_inspector.Cancel();
  } else {
    g_inspector.Reset();
  }
  g_picture_press.suppressed = g_picture_press.suppressed || !g_picture_press.action.empty();
  g_picture_press.action.clear();
}

void CaptureAnalysisScene(GuiState& state, const LUMICE_RaypathAnalysisRequest& request, ScenePtr submitted_scene,
                          unsigned long long epoch, unsigned long long generation_floor) {
  if (state.use_lamp && LampAnalysis(state)) {
    SyncPathPreview(state);
  }
  const bool keep_lamp =
      state.use_lamp && LampAnalysis(state) && (state.analysis.inspector_open || g_lamp_inspector.bound);
  if (keep_lamp) {
    if (!g_lamp_inspector.bound && state.analysis.list.SelectedEntry()) {
      RememberLampSelection(state);
    }
    ClearCanvasPath(true);
    g_path_key.clear();
    g_path_discovery_generation = 0;
    g_path_scene_invalidated = false;
    g_inspector_focus = false;
    g_lamp_inspector.following = true;
    g_lamp_inspector.parameters = state.analysis.list.Parameters();
    g_lamp_inspector.notice =
        g_lamp_inspector.bound ?
            "Discovery running. Previous frozen result retained; waiting for a complete final read." :
            "Discovery running. Select an AnalysisList row when results are available.";
  } else {
    state.analysis.inspector_open = false;
    ResetAnalyzeWorkspace(false);
  }
  ++g_analysis_generation;
  const auto parameters = state.analysis.list.Parameters();
  state.analysis.list = {};
  auto& list = state.analysis.list;
  list.SetRegion(parameters.region);
  list.SetConeCenter(parameters.cone_center, parameters.cone_center_valid);
  list.SetDisplayRadius(parameters.display_radius_deg);
  list.SetReadSymmetry(parameters.symmetry);
  list.SetBudget(parameters.ray_num_millions, parameters.infinite);
  state.analysis.started = true;
  state.analysis_run_in_progress = true;
  auto capture = std::make_shared<GuiState::RaypathAnalysisSession::Capture>();
  capture->document = static_cast<const SceneDocument&>(state);
  capture->submitted_scene = submitted_scene ? std::move(submitted_scene) : BuildScene(state, SceneIntent::kSimCommit);
  capture->request = request;
  capture->epoch = epoch;
  list.BeginCapture(state.use_lamp, generation_floor);
  for (const auto& [pool, core] : ComputeCrystalPoolToCoreIdMap(state)) {
    capture->core_to_pool.emplace(core, pool);
  }
  std::vector<bool> layer_multi_crystal;
  for (const auto& layer : state.layers) {
    layer_multi_crystal.push_back(layer.entries.size() > 1);
  }
  list.SetSceneDisplay(capture->core_to_pool, std::move(layer_multi_crystal));
  state.analysis.capture = std::move(capture);
  std::copy(request.cone_center, request.cone_center + 3, state.analysis.analyzed_cone_center.begin());
  state.analysis_result.analyzed_scene = GuiState::AnalysisSceneIdentity::From(state);
  state.analysis.message.clear();
  state.analysis.summary_key.clear();
  state.analysis.summary.clear();
  state.analysis.scroll_to.reset();
}

bool AdoptAnalysisSnapshot(GuiState& state, const std::shared_ptr<const presenter::AnalysisListPayload>& payload) {
  if (!payload) {
    return false;
  }
  // The poller publishes generation/info only; the list reads rows under its own symmetry.
  auto next = std::make_shared<presenter::AnalysisListPayload>(*payload);
  next->analyzed_cone_center = state.analysis.analyzed_cone_center;
  return state.analysis.list.Adopt(next);
}

void FinishAnalysisRun(GuiState& state, const std::shared_ptr<const presenter::AnalysisListPayload>& payload,
                       bool stopped) {
  auto& list = state.analysis.list;
  RevokeClosedLampFollow(state);
  if (list.Selection()) {
    g_lamp_inspector.following = false;
  }
  // Do not replace a good partial table with info-only rows before a read succeeds.
  // The first result can be this final read; the poller need not have published one.
  if (payload && payload->info.present) {
    list.Adopt(payload);
  }
  const bool read = payload && payload->info.present && list.ApplyRead(payload);
  // Stop may precede the first consumed batch. Absence is only expected then;
  // losing an existing result or completing naturally without one is a failure.
  const bool stopped_without_result = stopped && payload && !payload->info.present && !list.Payload();
  list.SetRunStatus(read || stopped_without_result ?
                        (stopped ? presenter::AnalysisRunStatus::kStopped : presenter::AnalysisRunStatus::kCompleted) :
                        presenter::AnalysisRunStatus::kFailed);
  state.analysis.started = false;
  state.analysis_run_in_progress = false;
  if (g_lamp_inspector.following) {
    if (!state.use_lamp || !LampAnalysis(state)) {
      g_lamp_inspector = {};
    } else if (!SamePathReduction(g_lamp_inspector.parameters, list.Parameters()) || list.Selection()) {
      g_lamp_inspector.following = false;
    } else if (!read || stopped) {
      g_lamp_inspector.notice =
          stopped ? "Discovery stopped with partial list results." : "Discovery final read failed.";
      g_lamp_inspector.notice +=
          g_lamp_inspector.bound ? " Previous frozen result retained;" : " No frozen path selected;";
      g_lamp_inspector.notice += " path presence is unresolved.";
    } else {
      const auto match =
          g_lamp_inspector.identity ?
              list.FindLampPath(*g_lamp_inspector.identity, DocumentValue(state.analysis.capture->document)) :
              presenter::LampPathMatch{};
      g_lamp_inspector.following = false;
      if (match.status == presenter::LampPathMatchStatus::kMatched) {
        list.Select(match.selection);
      } else {
        g_lamp_inspector.bound = false;
        g_lamp_inspector.origin.clear();
        g_lamp_inspector.identity.reset();
        g_inspector.Reset(true);
        g_inspector.SetInspectorOpen(false);
        switch (match.status) {
          case presenter::LampPathMatchStatus::kMissing:
            g_lamp_inspector.notice = "Previous path not found in this completed run. This does not prove zero light.";
            break;
          case presenter::LampPathMatchStatus::kAmbiguous:
            g_lamp_inspector.notice = "Previous path cannot be identified uniquely in this run. Select another row.";
            break;
          default:
            g_lamp_inspector.notice = "Previous path identity unavailable. Select another AnalysisList row.";
            break;
        }
      }
    }
  }
}

void InterruptAnalysisRun(GuiState& state) {
  state.analysis.list.SetRunStatus(presenter::AnalysisRunStatus::kInterrupted);
  if (g_lamp_inspector.following) {
    g_lamp_inspector.notice =
        g_lamp_inspector.bound ?
            "Discovery interrupted. Previous frozen result retained; path presence is unresolved." :
            "Discovery interrupted. No frozen path selected; path presence is unresolved.";
  }
  state.analysis.started = false;
  state.analysis_run_in_progress = false;
}

void SyncAnalysisRun(GuiState& state, const PreviewSnapshot* snapshot, AnalysisRunSource& source) {
  auto& list = state.analysis.list;
  state.analysis_run_in_progress = presenter::AnalysisListInProgress(state.analysis.started, list.RunStatus());
  if (!state.analysis.started || !state.analysis.capture ||
      list.RunStatus() != presenter::AnalysisRunStatus::kRunning || !snapshot || !snapshot->valid) {
    return;
  }
  const auto epoch = state.analysis.capture->epoch;
  if (snapshot->epoch > epoch || (snapshot->epoch == epoch && snapshot->session_kind != LUMICE_SESSION_ANALYSIS)) {
    InterruptAnalysisRun(state);
    return;
  }
  if (snapshot->epoch != epoch) {
    return;
  }
  if (snapshot->lifecycle == LUMICE_LIFECYCLE_COMPLETED) {
    const auto drain = source.Drain();
    if (!drain) {
      FinishAnalysisRun(state, {}, false);
      return;
    }
    if (drain->current_epoch > epoch) {
      InterruptAnalysisRun(state);
      return;
    }
    const LUMICE_SimLifecycleResult lifecycle{ snapshot->lifecycle, epoch, snapshot->session_kind };
    if (ShouldSelfPause(lifecycle, *drain)) {
      // Forced final read: a cached partial read at the same generation is not
      // completion evidence. The busy gate stays closed throughout this read.
      FinishAnalysisRun(state, source.Read(), false);
      return;
    }
  }
  const auto held = list.Payload() ? list.Payload()->info.snapshot_generation : 0ULL;
  if (snapshot->analysis && snapshot->analysis->info.snapshot_generation > held) {
    const auto next = source.Read();
    if (next && next->info.present && next->info.snapshot_generation >= snapshot->analysis->info.snapshot_generation &&
        list.Adopt(next)) {
      list.ApplyRead(next);
    }
  }
}

static std::optional<presenter::InspectorInput> AnalysisPathInput(const GuiState& state, std::string& reason) {
  const auto chain = state.analysis.list.SelectedChain();
  if (!chain) {
    reason = "Select a raypath first.";
    return std::nullopt;
  }
  if (chain->chain.size() != 1) {
    reason = "Inspector accepts one crystal path, not a multiple-scattering chain.";
    return std::nullopt;
  }
  const auto& segment = chain->chain.front();
  if (!state.analysis.capture) {
    reason = "The captured scene is unavailable. Run Analyze again.";
    return std::nullopt;
  }
  const auto found = state.analysis.capture->core_to_pool.find(segment.crystal_id);
  if (!state.analysis.capture || found == state.analysis.capture->core_to_pool.end() || found->second < 0 ||
      !state.analysis.capture->document.crystals.Contains(found->second)) {
    reason = "The captured crystal is unavailable. Run Analyze again.";
    return std::nullopt;
  }
  const auto& crystal = state.analysis.capture->document.crystals[found->second];
  presenter::InspectorInput input;
  FillCrystalParam(crystal, &input.ensemble);
  input.symmetry = LampAnalysis(state) ? chain->symmetry : state.analysis.list.Parameters().symmetry;
  const auto& wire = input.ensemble;
  input.faces = segment.faces;
  input.shape.kind = wire.type;
  input.shape.height = wire.type == 0 ? wire.height.center : wire.prism_h.center;
  for (int i = 0; i < 6; ++i) {
    input.shape.face_distance[i] = wire.face_distance[i].center;
  }
  if (wire.type != 0) {
    input.shape.upper_h = wire.upper_h.center;
    input.shape.lower_h = wire.lower_h.center;
    input.shape.upper_wedge_deg = wire.upper_wedge_angle;
    input.shape.lower_wedge_deg = wire.lower_wedge_angle;
  }
  input.law = presenter::AxisLawFromScene(wire);
  const auto& document = state.analysis.capture->document;
  double source[3];
  AltAzToDir(static_cast<double>(document.use_lamp ? document.lamp.altitude : document.sun.altitude), 0.0, source);
  // Analytic source/sky vectors point at the sky; the engine helper returns propagation.
  std::transform(source, source + 3, input.sun.begin(), [](double value) { return -value; });
  if (document.use_lamp) {
    input.lamp = AnalysisLampInput(document.lamp);
  }
  // Explicit red/blue endpoint comparison, not a reweighting of the captured MC spectrum.
  input.wavelength_indices = { 1.307, 1.317 };
  reason.clear();
  return input;
}

std::optional<presenter::InspectorInput> AnalysisInspectorInput(const GuiState& state, std::string& reason) {
  if (state.use_lamp != LampAnalysis(state)) {
    reason = "The captured source differs from the live source. Run Analyze again.";
    return std::nullopt;
  }
  return AnalysisPathInput(state, reason);
}

std::string AnalysisSelectionSummary(const GuiState& state) {
  std::string reason;
  const auto input = AnalysisPathInput(state, reason);
  if (!input) {
    return reason;
  }
  LUMICE_AnalyzeDecomposition decomposition{};
  const auto error = presenter::QueryInspectorDecomposition(*input, decomposition);
  if (error != LUMICE_OK) {
    return "Path decomposition unavailable (error " + std::to_string(static_cast<int>(error)) + ").";
  }
  const char* skeleton = presenter::SkeletonName(presenter::RecommendSkeleton(input->law).family);
  if (input->lamp && presenter::RecommendSkeleton(input->law).family == presenter::Skeleton::kRandom) {
    presenter::AnalyzeViewModel reference;
    reference.SetRecommendation(input->law);
    LUMICE_AnalyzeManifold manifold{};
    int dimension = 0;
    if (presenter::InspectorLampManifold(*input, reference, manifold) == LUMICE_OK &&
        LUMICE_AnalyzeManifoldValidate(&manifold, &dimension) == LUMICE_OK && dimension == 2) {
      skeleton = "Fixed-tilt spin";
    }
  }
  char text[192];
  std::snprintf(text, sizeof(text), "Wedge %.3f deg | slab %s | %s", decomposition.wedge_angle * kDegreesPerRadian,
                decomposition.slab ? "yes" : "no", skeleton);
  if (LampAnalysis(state)) {
    std::vector<std::vector<int>> members;
    if (presenter::ExpandPhysicalMembers(input->ensemble, input->faces, input->symmetry, members) != LUMICE_OK) {
      return "Physical members unavailable; nominal intrinsic decomposition only. " + std::string(text);
    }
    return "Lamp | " + std::to_string(members.size()) + " physical members (including unobserved) | " + text +
           " | nominal crystal; n=1.31; no Lamp brightness";
  }
  return text;
}

bool OpenAnalysisInspector(GuiState& state) {
  if (!AnalysisCapabilities(state).HasInspectorPanes()) {
    state.analysis.message = "Select a frozen single-crystal row for Distance Profile; analytic panes remain Sun-only.";
    return false;
  }
  std::string reason;
  const auto input = AnalysisInspectorInput(state, reason);
  if (!input) {
    state.analysis.message = reason;
    return false;
  }
  SyncPathPreview(state);
  if (input->lamp && !state.analysis.list.Selection()) {
    state.analysis.message = "Scene changed. Run Analyze and select a frozen Lamp row again.";
    return false;
  }
  // Explicit inspection may read captured inputs, but never reinstates stale main-picture ink.
  if (!g_path_active) {
    g_captured_inspector_requested = true;
    g_path_key = state.analysis.list.Selection().value_or("");
    g_path_symmetry = state.analysis.list.Parameters().symmetry;
    g_inspector.Open(*input, g_analysis_generation, FrozenLampForSelection(state));
    g_inspector.SetBandSumEnabled(false);
  }
  state.analysis.inspector_open = true;
  RememberLampSelection(state);
  g_inspector.SetInspectorOpen(true);
  if (input->lamp && !g_path_scene_invalidated) {
    SetDensityVisible(true);
  }
  g_inspector_focus = true;
  return true;
}

bool ExcludeAnalysisSelection(GuiState& state) {
  auto document = DocumentValue(state);
  const char* reason = ExcludeReason(state, document);
  if (*reason) {
    state.analysis.message = reason;
    return false;
  }
  if (!state.analysis.list.Exclude(document)) {
    return false;
  }
  // Preserve all non-filter document values. Decode only the presenter's changed filter rows.
  auto filters = state.filters;
  const auto original_limit = static_cast<size_t>(state.filters.NextKey());
  for (size_t slot = 0; slot < document.filters.size(); ++slot) {
    if (slot < original_limit && !state.filters.Contains(static_cast<int>(slot))) {
      continue;
    }
    const auto& value = document.filters[slot];
    FilterConfig filter;
    filter.name = value.name;
    filter.action = value.action;
    filter.sym_p = (value.symmetry & 1) != 0;
    filter.sym_b = (value.symmetry & 2) != 0;
    filter.sym_d = (value.symmetry & 4) != 0;
    // Exclude only appends. Keep the complete original rows, including
    // drafts, disabled candidates and imported empty-text wildcards.
    size_t prefix = 0;
    if (state.filters.Contains(static_cast<int>(slot))) {
      filter = state.filters[slot];
      prefix = CompiledFilter(filter).param.size();
      if (value.rows.size() == prefix) {
        continue;
      }
      // Add to the current selection without awakening other candidates.
      CommitFilterSolo(filter.param);
    }
    for (size_t row = prefix; row < value.rows.size(); ++row) {
      filter.param.push_back({ value.rows[row], ParseSummandText(value.rows[row]) });
    }
    if (filters.Contains(static_cast<int>(slot))) {
      filters[slot] = std::move(filter);
    } else {
      filters.Insert(std::move(filter));
    }
  }
  bool changed = filters != state.filters;
  state.filters = std::move(filters);
  for (size_t l = 0; l < document.layers.size(); ++l) {
    for (size_t e = 0; e < document.layers[l].size(); ++e) {
      auto& slot = state.layers[l].entries[e].filter_id;
      const auto next = document.layers[l][e].filter_slot;
      if (slot != next) {
        // Eligibility only sees contributing layers; assignment preserves the
        // original linked pair across the complete stored document.
        state.AssignLinkedFilter(state.layers[l].entries[e].crystal_id, slot, next);
        changed = true;
      }
    }
  }
  if (changed) {
    state.MarkStructHardDirty();
  }
  state.analysis.message =
      IsModified(state.sim_state) || changed ?
          "Excluded in the scene filter. Click Run in the top bar first, then Run Analyze to measure the change." :
          "Excluded in the scene filter. Run Analyze again to measure the change.";
  return true;
}

void RenderAnalyzeInspectorWindow(GuiState& state) {
  SyncPathPreview(state);
  g_inspector.SetInspectorOpen(
      state.analysis.inspector_open &&
      (LampAnalysis(state) ? g_lamp_inspector.bound : AnalysisCapabilities(state).HasInspectorPanes()));
  g_inspector.SetMainSkyOpen(g_path_active && state.workspace.mode == GuiState::WorkspaceMode::kAnalyze);
  g_inspector.Poll();
  if (!state.analysis.inspector_open) {
    g_inspector.Apply({ InspectorEdit::Kind::kHoveredEvent, -1 });
    return;
  }
  if (LampAnalysis(state)) {
    components::PreparePictureCompanionWindow(ImVec2(UiPx(780), UiPx(500)), g_inspector_scale);
  } else {
    components::PrepareFloatingWindow(ImVec2(UiPx(1100), UiPx(740)), g_inspector_scale);
  }
  if (g_inspector_focus) {
    components::FocusPathInspector();
    g_inspector_focus = false;
  }
  components::SetNextOwnedToolViewport();
  if (ImGui::Begin("Path Inspector", &state.analysis.inspector_open, ImGuiWindowFlags_NoCollapse)) {
    if (LampAnalysis(state)) {
      if (!g_lamp_inspector.origin.empty()) {
        ImGui::TextWrapped("%s", g_lamp_inspector.origin.c_str());
      }
      if (!g_lamp_inspector.notice.empty()) {
        ImGui::TextWrapped("%s", g_lamp_inspector.notice.c_str());
      }
    }
    if (g_path_scene_invalidated) {
      ImGui::TextWrapped("Scene changed. Inspecting the captured scene. Run Analyze to refresh.");
    }
    if (!LampAnalysis(state) || g_lamp_inspector.bound) {
      if (LampAnalysis(state)) {
        g_inspector.density_eye =
            PreviewAnnotationView(state, std::max(1, g_panorama_vp.vp_w), std::max(1, g_panorama_vp.vp_h));
      }
      views::DrawPathInspector(g_inspector, DrawInspectorSky);
    } else if (g_lamp_inspector.notice.empty()) {
      ImGui::TextWrapped("No path selected. Select an AnalysisList row to inspect it.");
    }
  }
  ImGui::End();
  if (!state.analysis.inspector_open) {
    SyncPathPreview(state);
    g_inspector.SetInspectorOpen(false);
  }
}

void RenderAnalyzeWorkspace(GLFWwindow* window, float width, float height) {
  SyncPathPreview(g_state);
  g_inspector.SetMainSkyOpen(g_path_active);
  g_inspector.Poll();
  // Store only the user's preferred design width; the shell owns all collapse geometry.
  static float list_width = 330;
  auto shell = components::ComputeWorkspaceShell(width, height, kRightPanelWidth, list_width,
                                                 g_state.left_panel_collapsed, g_state.right_panel_collapsed, 6);
  if (!g_state.right_panel_collapsed) {
    const float available = width - shell.left_width - shell.divider_width;
    const float list_min = std::min(UiPx(270), available * 0.55f);
    const float list_max = std::max(list_min, available - std::min(UiPx(300), available * 0.4f));
    shell = components::ComputeWorkspaceShell(width, height, kRightPanelWidth,
                                              std::clamp(UiPx(list_width), list_min, list_max) / CurrentUiScale(),
                                              g_state.left_panel_collapsed, false, 6);
    const float divider_x = components::DrawWorkspaceSplitter(
        shell.MiddleX() + shell.middle_width, shell.top, shell.divider_width, shell.height,
        shell.left_width + available - list_max, shell.left_width + available - list_min);
    if (std::abs(divider_x - shell.left_width - shell.middle_width) > 0.01f) {
      list_width = (width - divider_x - shell.divider_width) / CurrentUiScale();
      shell = components::ComputeWorkspaceShell(width, height, kRightPanelWidth, list_width,
                                                g_state.left_panel_collapsed, false, 6);
    }
  }
  constexpr auto flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus;
  if (g_state.left_panel_collapsed) {
    components::RenderCollapsedStrip(ICON_FA_CHEVRON_RIGHT, 0, shell.top, shell.height, &g_state.left_panel_collapsed);
  } else {
    SetNextPanelGeometry(0, shell.top, shell.left_width, shell.height);
    ImGui::Begin("##AnalyzeLeftPanel", nullptr, flags);
    DrawCrystalList(g_state);
    RenderSunControls(g_state);
    RenderViewControlsGroup(g_state);
    ImGui::Separator();
    ImGui::TextUnformatted("Display");
    RenderDisplayTimeControlsGroup(g_state, /*host_bg_pick=*/false);
    ImGui::Separator();
    ImGui::TextUnformatted("Overlays");
    RenderOverlayControlsGroup(g_state);
    ImGui::End();
  }

  if (g_state.right_panel_collapsed) {
    components::RenderCollapsedStrip(ICON_FA_CHEVRON_LEFT, shell.RightX(), shell.top, shell.height,
                                     &g_state.right_panel_collapsed);
  } else {
    SetNextPanelGeometry(shell.RightX(), shell.top, shell.right_width, shell.height);
    ImGui::Begin("##AnalyzeShareList", nullptr, flags | ImGuiWindowFlags_NoScrollbar);
    DrawAnalysisList(g_state);
    SyncPathPreview(g_state);
    ImGui::End();
  }
  SyncPathPreview(g_state);
  components::BeginWorkspacePicture(
      "##AnalyzePanorama", shell,
      flags | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  components::DrawPictureToolbar([&](float available) { DrawAnalyzeToolbar(g_state, available); });
  DrawMainPicture(window);
  components::EndWorkspacePicture();
}

void RenderWorkspacePanels(GLFWwindow* window, float width, float height) {
  g_main_picture_hovered = false;
  SyncPathPreview(g_state);
  g_preview_vp.active = false;
  g_preview_vp.curve_labels.clear();
  g_panorama_vp.active = false;
  g_panorama_vp.curve_labels.clear();
  if (g_state.workspace.mode == GuiState::WorkspaceMode::kAnalyze) {
    RenderAnalyzeWorkspace(window, width, height);
  } else {
    g_picture_press = {};
    RenderLeftPanel(height);
    RenderRightPanel(window, width, height);
    RenderPreviewPanel(window, width, height);
  }
}
}  // namespace lumice::gui
