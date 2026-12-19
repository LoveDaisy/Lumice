#include "gui/file_io.hpp"

#include <nlohmann/json.hpp>

#include "gui/app.hpp"
#include "gui/gui_state.hpp"
namespace lumice::gui {
// Use the writer's projection, not a second list of fields. An unencodable edit must
// never make a destructive action look safe, even if the baseline is also unavailable.
static std::string ProjectBaseline(const SceneDocument& document) {
  try {
    return SerializeGuiStateJson(document);
  } catch (const nlohmann::json::exception&) {
    return {};
  }
}

void GuiState::RememberProject() {
  saved_project = ProjectBaseline(*this);
  next_file_indicator_update = 0;
}

bool GuiState::HasUnsavedChanges() const {
  return saved_project.empty() || saved_project != ProjectBaseline(*this);
}

bool SaveLmcFile(const std::filesystem::path& path, const GuiState& state, const PreviewRenderer& preview,
                 bool save_texture) {
  ProjectTextureView texture;
  if (save_texture && preview.HasCpuTexture()) {
    texture = { preview.GetCpuTextureWidth(),     preview.GetCpuTextureHeight(), preview.GetCpuTextureMode(),
                preview.GetTextureData(),         preview.GetXyzTextureData(),   preview.GetXyzHalfTextureData(),
                preview.GetXyzHalfTextureScale(), preview.GetXyzTextureMeta() };
  }
  return SaveLmcFile(path, static_cast<const SceneDocument&>(state), texture);
}
static void PublishLoadNotices() {
  for (const auto& notice : TakeDocumentLoadNotices())
    AppendLoadNotice(notice);
}
bool DeserializeFromJson(const std::string& json, GuiState& state) {
  SceneDocument document;
  bool ok = DeserializeFromJson(json, document);
  if (ok) {
    state = GuiState{};
    static_cast<SceneDocument&>(state) = std::move(document);
  }
  PublishLoadNotices();
  return ok;
}
bool DeserializeGuiStateJson(const std::string& json, GuiState& state) {
  SceneDocument document;
  bool ok = DeserializeGuiStateJson(json, document);
  if (ok) {
    state = GuiState{};
    static_cast<SceneDocument&>(state) = std::move(document);
  }
  PublishLoadNotices();
  return ok;
}
bool LoadLmcFile(const std::filesystem::path& path, GuiState& state, LmcTexture& texture) {
  SceneDocument document;
  bool ok = LoadLmcFile(path, document, texture);
  if (ok) {
    state = GuiState{};
    static_cast<SceneDocument&>(state) = std::move(document);
  }
  PublishLoadNotices();
  return ok;
}
}  // namespace lumice::gui
