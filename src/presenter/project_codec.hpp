#pragma once
#include <filesystem>
#include <string>

#include "presenter/project_texture.hpp"
#include "presenter/scene_document.hpp"
namespace lumice::gui {
inline constexpr int kGuiStateSchemaVersion = 4;
struct LmcTexture {
  int width = 0;  // 0x0 = the file carried no texture section
  int height = 0;
  TextureMode mode = TextureMode::kSrgbComposited;
  std::vector<unsigned char> srgb;  // kSrgbComposited / kSrgbRadiance: width*height*3 bytes
  std::vector<float> xyz;           // kXyz, float32 storage: width*height*3 floats (v5)
  std::vector<uint16_t> xyz_half;   // kXyz, binary16 storage: width*height*3 bits (v6)
  float xyz_half_scale = 0.0f;      // companion of xyz_half: the storage scale the file recorded
  XyzTextureMeta meta;              // kXyz only; default (all zero) otherwise

  bool HasPixels() const { return width > 0 && height > 0; }
  // Which kXyz storage this texture holds. False for a v5 section (or a non-XYZ one, where the
  // answer is meaningless); true for a v6 section.
  bool XyzStorageIsHalf() const { return !xyz_half.empty(); }
};

// Borrowed CPU storage: the codec never uploads or duplicates a renderer's frame.
struct ProjectTextureView {
  int width = 0, height = 0;
  TextureMode mode = TextureMode::kSrgbComposited;
  const unsigned char* srgb = nullptr;
  const float* xyz = nullptr;
  const uint16_t* xyz_half = nullptr;
  float xyz_half_scale = 0;
  XyzTextureMeta meta;
};
std::string SerializeGuiStateJson(const SceneDocument& state);
// Writer projection for unsaved-edit checks, excluding allocator bookkeeping. Empty on failure.
std::string ProjectBaseline(const SceneDocument& state);
// Failed syntax or typed-schema reads leave the previous document untouched.
bool DeserializeGuiStateJson(const std::string& json, SceneDocument& state);
struct ProjectSaveResult {
  enum Status { kSaved, kInvalidBindings, kInvalidColors, kSerialize, kIo } status;
  explicit operator bool() const { return status == kSaved; }
};
// Writes v11 for persisted legacy multi-match rules, v10 for filter switches/Solo, v9 for exclusive
// Colors alone and v8 otherwise. The reader accepts versions 1 through 11.
// Pixel pointers are borrowed only for this call, never uploaded or retained.
ProjectSaveResult SaveLmcFile(const std::filesystem::path& path, const SceneDocument& state,
                              const ProjectTextureView& texture = {});
// A failed read leaves the previous document untouched; texture is meaningful only on success.
bool LoadLmcFile(const std::filesystem::path& path, SceneDocument& state, LmcTexture& texture);
const char* ShapeDistTypeToString(ShapeDistType type);
int TakeShapeDistDowngradeCount();
int TakeFilterNoPredicateDowngradeCount();
int TakeRaypathCommaMigratedCount();
int TakeInvalidSummandRowCount();
}  // namespace lumice::gui
