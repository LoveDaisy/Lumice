#include "gui/user_defaults.hpp"

#include "gui/file_io.hpp"
namespace lumice::gui {
namespace {
void ResetIneligibleScalarFields(GuiState& state) {
  const GuiState factory{};
  state.use_gpu_backend = factory.use_gpu_backend;
  state.worker_count = factory.worker_count;
  state.entry_edit_preview_style = factory.entry_edit_preview_style;
}
}  // namespace
void ApplyAppPreferencesOverride(GuiState& state, const nlohmann::json& doc) {
  if (const std::optional<bool> use_gpu = ReadUseGpuBackendFromDoc(doc); use_gpu.has_value()) {
    state.use_gpu_backend = *use_gpu;
  }
  if (const std::optional<int> workers = ReadWorkerCountFromDoc(doc); workers.has_value()) {
    state.worker_count = *workers;
  }
  if (const auto style = ReadEntryEditPreviewStyleFromDoc(doc); style.has_value()) {
    state.entry_edit_preview_style = *style;
  }
}

void ResetIneligibleScalarsThenApplyAppOverride(GuiState& state, const nlohmann::json& doc, bool has_dir) {
  // Order is the invariant; see this function's declaration in user_defaults.hpp for why the two
  // calls live in one body and why the reset half is not gated on has_dir.
  ResetIneligibleScalarFields(state);
  if (has_dir) {
    ApplyAppPreferencesOverride(state, doc);
  }
}


GuiState MakeNewDocumentState(std::optional<std::filesystem::path> dir) {
  GuiState state;
  nlohmann::json doc;
  static_cast<SceneDocument&>(state) = LoadDefaultDocument(dir, &doc);
  ResetIneligibleScalarsThenApplyAppOverride(state, doc, doc.is_object());
  SeedDefaultDocumentContents(state);
  return state;
}
}  // namespace lumice::gui
