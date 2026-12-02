#pragma once

#include <memory>
#include <optional>
#include <string>

#include "presenter/analysis_list.hpp"
#include "presenter/inspector_data.hpp"

struct GLFWwindow;

namespace lumice::gui {
struct GuiState;
class AnalyzeRuntime;
enum class AnalyzePictureMode;

// MC discovery is separate from the literal-path Inspector. Only this adapter translates
// document slots and frozen engine crystal ids; list semantics belong to the presenter.
void CaptureAnalysisScene(GuiState& state, const LUMICE_RaypathAnalysisRequest& request);
bool AdoptAnalysisSnapshot(GuiState& state, const std::shared_ptr<const presenter::AnalysisListPayload>& payload);
std::optional<presenter::InspectorInput> AnalysisInspectorInput(const GuiState& state, std::string& reason);
std::string AnalysisSelectionSummary(const GuiState& state);
bool ExcludeAnalysisSelection(GuiState& state);
bool OpenAnalysisInspector(GuiState& state);
AnalyzeRuntime& WorkspaceInspector();
AnalyzePictureMode AnalyzeMainPictureMode();
bool AnalysisPathPreviewActive();
void ResetAnalyzeWorkspace(bool revert);
void RenderAnalyzeInspectorWindow(GuiState& state);
void RenderAnalyzeWorkspace(GLFWwindow* window, float window_width, float window_height);
}  // namespace lumice::gui
