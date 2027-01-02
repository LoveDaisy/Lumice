#ifndef SERVER_C_API_SCENE_INTERNAL_H_
#define SERVER_C_API_SCENE_INTERNAL_H_
#include <nlohmann/json.hpp>

#include "config/config_manager.hpp"
#include "include/lumice_editor.h"
#include "include/lumice_scene.h"
struct LUMICE_Scene_ {
  lumice::ConfigManager config;
  nlohmann::json root;
};
const nlohmann::json& SceneRoot(const LUMICE_Scene* scene);
nlohmann::json CrystalShapeToJson(const LUMICE_CrystalShape& crystal);
nlohmann::json CrystalToJson(const LUMICE_CrystalShape& crystal, int id);
namespace lumice::capi {
inline bool IsValidMarkerId(int id) {
  return id >= 0 && id < LUMICE_MAX_CONFIG_MARKERS;
}
}  // namespace lumice::capi
#endif
