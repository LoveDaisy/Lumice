#pragma once

#include <memory>
#include <optional>
#include <string>

#include "presenter/analysis_list.hpp"
#include "presenter/engine_scene_bridge.hpp"
#include "presenter/inspector_data.hpp"

struct GLFWwindow;

namespace lumice::gui {
struct GuiState;
class AnalyzeRuntime;
struct AnalyzeCanvasLayers;

// MC discovery is separate from the literal-path Inspector. Only this adapter translates
// document slots and frozen engine crystal ids; list semantics belong to the presenter.
void CaptureAnalysisScene(GuiState& state, const LUMICE_RaypathAnalysisRequest& request, ScenePtr submitted_scene = {},
                          unsigned long long epoch = 0, unsigned long long generation_floor = 0);
bool AdoptAnalysisSnapshot(GuiState& state, const std::shared_ptr<const presenter::AnalysisListPayload>& payload);
std::optional<presenter::InspectorInput> AnalysisInspectorInput(const GuiState& state, std::string& reason);
std::string AnalysisSelectionSummary(const GuiState& state);
bool ExcludeAnalysisSelection(GuiState& state);
bool OpenAnalysisInspector(GuiState& state);
AnalyzeRuntime& WorkspaceInspector();
AnalyzeCanvasLayers AnalyzeMainCanvasLayers();
bool AnalysisPathPreviewActive();
void ResetAnalyzeWorkspace(bool revert);
void RenderAnalyzeInspectorWindow(GuiState& state);
void RenderAnalyzeWorkspace(GLFWwindow* window, float window_width, float window_height);
}  // namespace lumice::gui
