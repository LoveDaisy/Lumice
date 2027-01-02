#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <variant>

#include "core/scene_values.hpp"
#include "server/c_api_scene_internal.hpp"
#include "util/logger.hpp"
#include "util/path_utils.hpp"

namespace {
LUMICE_ErrorCode Diagnose(LUMICE_SceneDiagnostic* diagnostic, LUMICE_ErrorCode code, const char* message,
                          size_t byte = 0) {
  if (diagnostic) {
    *diagnostic = {};
    diagnostic->code = code;
    diagnostic->byte_offset = byte;
    if (message) {
      const size_t n = std::min(std::strlen(message), sizeof(diagnostic->message) - 1);
      std::memcpy(diagnostic->message, message, n);
    }
  }
  if (!diagnostic && code != LUMICE_OK && message) {
    LOG_ERROR("config: {}", message);
  }
  return code;
}

template <typename Reader>
LUMICE_ErrorCode ReadScene(Reader read, LUMICE_Scene** out, LUMICE_SceneDiagnostic* diagnostic) {
  if (out) {
    *out = nullptr;
  }
  if (!out) {
    return Diagnose(diagnostic, LUMICE_ERR_NULL_ARG, "null scene output");
  }
  std::string context;
  try {
    auto scene = std::make_unique<LUMICE_Scene_>();
    const nlohmann::json authored = read();
    if (authored.is_object() && authored.contains("scene") && authored["scene"].is_object()) {
      const auto& fields = authored["scene"];
      if (fields.contains("max_hits") && !fields["max_hits"].is_number())
        context = "scene.max_hits: ";
    }
    lumice::from_json(authored, scene->config);
    scene->root = scene->config;
    // Core's crystal writer emits shape/axis but omits the enclosing variant tag.
    // Complete that envelope from the parsed variant so canonical JSON is readable.
    for (auto& crystal : scene->root["crystal"]) {
      const auto id = crystal.at("id").get<lumice::IdType>();
      crystal["type"] = std::holds_alternative<lumice::PrismCrystalParam>(scene->config.crystals_.at(id).param_) ?
                            "prism" :
                            "pyramid";
    }
    // The first authored renderer defines CLI --roi frame and GUI import's default.
    // Preserve that semantic order while using only normalized Core renderer values.
    auto renderers = nlohmann::json::array();
    std::set<lumice::IdType> emitted;
    for (const auto& renderer : authored.at("render")) {
      const auto id = renderer.at("id").get<lumice::IdType>();
      if (emitted.insert(id).second)
        renderers.push_back(scene->config.renderers_.at(id));
    }
    scene->root["render"] = std::move(renderers);
    scene->root["scene"]["ray_allocation"] = scene->config.scene_.ray_allocation_;
    // Core omits empty containers on export; its reader requires these sections.
    for (const char* key : { "crystal", "filter", "render" }) {
      if (!scene->root.contains(key) || scene->root[key].is_null()) {
        scene->root[key] = nlohmann::json::array();
      }
    }
    if (!scene->root["scene"].contains("scattering")) {
      scene->root["scene"]["scattering"] = nlohmann::json::array();
    }
    *out = scene.release();
    return Diagnose(diagnostic, LUMICE_OK, nullptr);
  } catch (const nlohmann::json::parse_error& error) {
    return Diagnose(diagnostic, LUMICE_ERR_INVALID_JSON, error.what(), error.byte);
  } catch (const nlohmann::json::out_of_range& error) {
    return Diagnose(diagnostic, LUMICE_ERR_MISSING_FIELD, error.what());
  } catch (const std::exception& error) {
    if (context.empty() && std::string(error.what()).find("max_hits") != std::string::npos)
      context = "scene.max_hits: ";
    const auto message = context + error.what();
    const bool missing = message.find("missing required") != std::string::npos ||
                         message.find("with no \"type\"") != std::string::npos ||
                         message.find("has no \"zenith\"") != std::string::npos;
    return Diagnose(diagnostic, missing ? LUMICE_ERR_MISSING_FIELD : LUMICE_ERR_INVALID_VALUE, message.c_str());
  } catch (...) {
    return Diagnose(diagnostic, LUMICE_ERR_UNKNOWN, "unknown configuration error");
  }
}
}  // namespace

size_t LUMICE_GetActiveScatteringLayerCount(LUMICE_LightSourceType type, size_t configured_count) {
  if (type != LUMICE_LIGHT_SUN && type != LUMICE_LIGHT_LAMP) {
    return 0;
  }
  return lumice::ActiveScatteringLayerCount(type == LUMICE_LIGHT_LAMP, configured_count);
}

LUMICE_ErrorCode LUMICE_SceneFromJsonWithDiagnostic(const char* text, LUMICE_Scene** out,
                                                    LUMICE_SceneDiagnostic* diagnostic) {
  if (!text) {
    if (out) {
      *out = nullptr;
    }
    return Diagnose(diagnostic, LUMICE_ERR_NULL_ARG, "null configuration text");
  }
  return ReadScene([&] { return nlohmann::json::parse(text); }, out, diagnostic);
}

LUMICE_ErrorCode LUMICE_SceneFromJsonFileWithDiagnostic(const char* filename, LUMICE_Scene** out,
                                                        LUMICE_SceneDiagnostic* diagnostic) {
  if (out) {
    *out = nullptr;
  }
  if (!filename || !out) {
    return Diagnose(diagnostic, LUMICE_ERR_NULL_ARG, "null configuration filename or output");
  }
  try {
    std::ifstream file(lumice::PathFromU8(filename));
    if (!file.is_open()) {
      return Diagnose(diagnostic, LUMICE_ERR_FILE_NOT_FOUND, "could not open configuration file for reading");
    }
    return ReadScene([&] { return nlohmann::json::parse(file); }, out, diagnostic);
  } catch (const std::exception& error) {
    return Diagnose(diagnostic, LUMICE_ERR_INVALID_VALUE, error.what());
  } catch (...) {
    return Diagnose(diagnostic, LUMICE_ERR_UNKNOWN, "unknown file error");
  }
}

LUMICE_ErrorCode LUMICE_SceneFromJson(const char* text, LUMICE_Scene** out) {
  return LUMICE_SceneFromJsonWithDiagnostic(text, out, nullptr);
}
LUMICE_ErrorCode LUMICE_SceneFromJsonFile(const char* filename, LUMICE_Scene** out) {
  return LUMICE_SceneFromJsonFileWithDiagnostic(filename, out, nullptr);
}
LUMICE_Scene* LUMICE_SceneClone(const LUMICE_Scene* scene) {
  try {
    return scene ? std::make_unique<LUMICE_Scene_>(*scene).release() : nullptr;
  } catch (...) {
    return nullptr;
  }
}
void LUMICE_SceneDestroy(LUMICE_Scene* scene) {
  const std::unique_ptr<LUMICE_Scene_> owner(scene);
}
const nlohmann::json& SceneRoot(const LUMICE_Scene* scene) {
  return scene->root;
}
LUMICE_ErrorCode LUMICE_SceneMergePatch(const LUMICE_Scene* scene, const char* patch, LUMICE_Scene** out,
                                        LUMICE_SceneDiagnostic* diagnostic) {
  if (!scene || !patch) {
    if (out) {
      *out = nullptr;
    }
    return Diagnose(diagnostic, LUMICE_ERR_NULL_ARG, "null scene or merge patch");
  }
  return ReadScene(
      [&] {
        auto root = scene->root;
        root.merge_patch(nlohmann::json::parse(patch));
        return root;
      },
      out, diagnostic);
}
LUMICE_ErrorCode LUMICE_SceneToJson(const LUMICE_Scene* scene, char* out, size_t size, size_t* length) {
  if (!scene) {
    return LUMICE_ERR_NULL_ARG;
  }
  try {
    const auto text = scene->root.dump();
    if (length) {
      *length = text.size();
    }
    if (out && size) {
      const auto n = std::min(text.size(), size - 1);
      std::memcpy(out, text.data(), n);
      out[n] = '\0';
    }
    return LUMICE_OK;
  } catch (...) {
    return LUMICE_ERR_INVALID_CONFIG;
  }
}
int LUMICE_SceneRendererCount(const LUMICE_Scene* scene) {
  return scene ? static_cast<int>(scene->config.renderers_.size()) : 0;
}
LUMICE_ErrorCode LUMICE_SceneGetRenderer(const LUMICE_Scene* scene, int index, LUMICE_SceneRendererInfo* out) {
  if (!scene || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (index < 0 || index >= LUMICE_SceneRendererCount(scene)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  const auto id = scene->root.at("render").at(index).at("id").get<lumice::IdType>();
  const auto& r = scene->config.renderers_.at(id);
  *out = {};
  out->id = r.id_;
  out->resolution_w = r.resolution_[0];
  out->resolution_h = r.resolution_[1];
  out->lens_type = static_cast<int>(r.lens_.type_);
  out->lens_fov = r.lens_.fov_;
  std::copy_n(r.lens_shift_, 2, out->lens_shift);
  out->overlap = r.overlap_;
  out->view_azimuth = r.view_.az_;
  out->view_elevation = r.view_.el_;
  out->view_roll = r.view_.ro_;
  out->visible = static_cast<int>(r.visible_);
  out->front = r.front_;
  out->ev_mode = static_cast<int>(r.ev_mode_);
  return LUMICE_OK;
}
