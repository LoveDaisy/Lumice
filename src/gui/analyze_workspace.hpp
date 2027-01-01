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
struct PreviewSnapshot;

// The host supplies non-waiting reads; the lifecycle adapter owns admission and
// terminal status. Keeping the source separate permits controlled interleavings.
class AnalysisRunSource {
 public:
  virtual ~AnalysisRunSource() = default;
  virtual std::optional<LUMICE_DrainResult> Drain() = 0;
  // Complete rows under the requested symmetry, with the frozen capture centre.
  // Null means failure; non-null with info.present=0 is a successful absent read.
  virtual std::shared_ptr<const presenter::AnalysisListPayload> Read() = 0;
};
void SyncAnalysisRun(GuiState& state, const PreviewSnapshot* snapshot, AnalysisRunSource& source);
void FinishAnalysisRun(GuiState& state, const std::shared_ptr<const presenter::AnalysisListPayload>& payload,
                       bool stopped);
void InterruptAnalysisRun(GuiState& state);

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
// Synchronize selection, frozen Inspector ownership and canvas validity without drawing.
void SyncPathPreview(GuiState& state);
void ResetAnalyzeWorkspace(bool revert);
void RenderAnalyzeInspectorWindow(GuiState& state);
void RenderAnalyzeWorkspace(GLFWwindow* window, float window_width, float window_height);
}  // namespace lumice::gui
