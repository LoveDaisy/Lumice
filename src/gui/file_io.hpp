#pragma once
#include "gui/file_dialogs.hpp"
#include "gui/preview_renderer.hpp"
#include "presenter/core_json_importer.hpp"
#include "presenter/engine_scene_bridge.hpp"
#include "presenter/project_codec.hpp"
namespace lumice::gui {
struct GuiState;
ProjectSaveResult SaveLmcFile(const std::filesystem::path& path, const GuiState& state, const PreviewRenderer& preview,
                              bool save_texture);
bool LoadLmcFile(const std::filesystem::path& path, GuiState& state, LmcTexture& texture);
bool DeserializeFromJson(const std::string& json, GuiState& state);
bool DeserializeGuiStateJson(const std::string& json, GuiState& state);
}  // namespace lumice::gui
