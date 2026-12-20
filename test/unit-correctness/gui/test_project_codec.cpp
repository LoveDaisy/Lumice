#include <gtest/gtest.h>
#include <stb_image_write.h>

#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <vector>

#include "presenter/document_json.hpp"
#include "presenter/field_schema.hpp"
#include "presenter/project_codec.hpp"

extern "C" unsigned char* stbi_zlib_compress(unsigned char*, int, int*, int);

namespace lumice::gui {
namespace {
using Json = nlohmann::json;
struct CodecFile {
  std::filesystem::path path =
      std::filesystem::temp_directory_path() /
      ("lumice-codec-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".lmc");
  ~CodecFile() {
    std::error_code ec;
    std::filesystem::remove(path, ec);
  }
};
template <typename T>
void Append(std::vector<unsigned char>& out, T value) {
  const auto* p = reinterpret_cast<const unsigned char*>(&value);
  out.insert(out.end(), p, p + sizeof(value));
}
void PngCallback(void* context, void* data, int size) {
  auto& out = *static_cast<std::vector<unsigned char>*>(context);
  const auto* bytes = static_cast<const unsigned char*>(data);
  out.insert(out.end(), bytes, bytes + size);
}
std::vector<unsigned char> Container(int version, uint32_t flags, const std::string& json,
                                     const std::vector<unsigned char>& texture) {
  std::vector<unsigned char> out;
  Append(out, uint32_t{ 0x00434d4c });
  Append(out, static_cast<uint32_t>(version));
  Append(out, flags);
  Append(out, uint64_t{ 44 });
  Append(out, static_cast<uint64_t>(json.size()));
  Append(out, texture.empty() ? uint64_t{ 0 } : uint64_t{ 44 + json.size() });
  Append(out, static_cast<uint64_t>(texture.size()));
  out.insert(out.end(), json.begin(), json.end());
  out.insert(out.end(), texture.begin(), texture.end());
  return out;
}
void Write(const CodecFile& file, const std::vector<unsigned char>& bytes) {
  std::ofstream out(file.path, std::ios::binary);
  out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}
// Authored independently of the writer: old pool documents and inline schema generations.
std::string HistoricalJson(int version) {
  if (version == 1) {
    return R"({"crystals":[{"id":41,"type":"prism","shape":{"height":2}}],
      "filters":[{"id":91,"raypath_text":"3,5"}],
      "scattering":[{"prob":0,"entries":[{"crystal_id":41,"filter_id":91}]}],
      "renderers":[{"lens_type":"linear","fov":61}],"overlay_horizon":true})";
  }
  const auto filter = version == 2 ? Json{ { "type", "entry_exit" }, { "entry", 3 }, { "exit", 5 } } :
                                     Json{ { "type", "sop" }, { "summands", { "3-5" } } };
  Json root = {
    { "layers",
      Json::array(
          { { { "prob", 0 },
              { "entries", Json::array({ { { "crystal", { { "type", "prism" }, { "shape", { { "height", 2 } } } } },
                                           { "filter", filter },
                                           { "proportion", 37 },
                                           { "enabled", false } } }) } } }) },
    { "renderer", { { "lens_type", "linear" }, { "fov", 61 } } }
  };
  if (version == 7)
    root["layers"][0]["entries"][0]["filter"]["summands"] = Json::array({ { { "text", "3-5" }, { "group", 9 } } });
  return root.dump();
}
class HistoricalProject : public testing::TestWithParam<int> {};
TEST_P(HistoricalProject, ReadsHistoricalPayloadAndTextureThenResaves) {
  const int version = GetParam();
  std::vector<unsigned char> section;
  uint32_t flags = 1;
  if (version <= 4) {
    const unsigned char rgb[3] = { 17, 31, 79 };
    ASSERT_NE(stbi_write_png_to_func(PngCallback, &section, 1, 1, 3, rgb, 3), 0);
    if (version == 4)
      flags |= 2;
  } else {
    const std::vector<float> xyz = { 2, 4, 6 };
    const std::vector<uint16_t> half = { 0x3c00, 0x4000, 0x4200 };
    const bool is_float = version == 5;
    Append(section, uint32_t{ 1 });
    Append(section, uint32_t{ 1 });
    Append(section, 2.0f);
    Append(section, 3.0f);
    Append(section, 4.0f);
    Append(section, uint32_t{ 1 });
    Append(section, uint32_t{ is_float ? 12u : 6u });
    Append(section, is_float ? 0.0f : 2.0f);
    int size = 0;
    auto* source = is_float ? reinterpret_cast<const unsigned char*>(xyz.data()) :
                              reinterpret_cast<const unsigned char*>(half.data());
    auto* compressed = stbi_zlib_compress(const_cast<unsigned char*>(source), is_float ? 12 : 6, &size, 8);
    ASSERT_NE(compressed, nullptr);
    section.insert(section.end(), compressed, compressed + size);
    std::free(compressed);
    flags |= 2 | (is_float ? 4 : 8);
  }
  CodecFile old_file, saved;
  Write(old_file, Container(version, flags, HistoricalJson(version), section));
  SceneDocument document;
  LmcTexture texture;
  ASSERT_TRUE(LoadLmcFile(old_file.path, document, texture));
  EXPECT_FALSE(document.use_lamp);
  EXPECT_FLOAT_EQ(document.lamp.eye_height, 1.6f);
  EXPECT_FLOAT_EQ(document.lamp.extinction_per_km, 0);
  ASSERT_EQ(document.layers.size(), 1u);
  EXPECT_FLOAT_EQ(document.crystals[document.layers[0].entries[0].crystal_id].height.center, 2);
  EXPECT_EQ(document.filters.size(), 1u);
  EXPECT_FLOAT_EQ(document.renderer.fov, 61);
  EXPECT_TRUE(document.layers[0].id.value != 0);
  EXPECT_EQ(texture.width, 1);
  if (version < 5) {
    EXPECT_EQ(texture.srgb, (std::vector<unsigned char>{ 17, 31, 79 }));
    EXPECT_EQ(texture.mode, version == 4 ? TextureMode::kSrgbRadiance : TextureMode::kSrgbComposited);
  } else {
    EXPECT_EQ(texture.mode, TextureMode::kXyz);
    EXPECT_FLOAT_EQ(texture.meta.mono_anchor, 4);
    EXPECT_EQ(texture.XyzStorageIsHalf(), version >= 6);
    if (version == 5)
      EXPECT_EQ(texture.xyz, (std::vector<float>{ 2, 4, 6 }));
    else
      EXPECT_EQ(texture.xyz_half, (std::vector<uint16_t>{ 0x3c00, 0x4000, 0x4200 }));
  }
  ProjectTextureView view{ texture.width,
                           texture.height,
                           texture.mode,
                           texture.srgb.empty() ? nullptr : texture.srgb.data(),
                           texture.xyz.empty() ? nullptr : texture.xyz.data(),
                           texture.xyz_half.empty() ? nullptr : texture.xyz_half.data(),
                           texture.xyz_half_scale,
                           texture.meta };
  ASSERT_TRUE(SaveLmcFile(saved.path, document, view));
  SceneDocument again;
  LmcTexture loaded;
  ASSERT_TRUE(LoadLmcFile(saved.path, again, loaded));
  EXPECT_EQ(SerializeGuiStateJson(again), SerializeGuiStateJson(document));
  EXPECT_EQ(loaded.srgb, texture.srgb);
  if (version >= 6)
    EXPECT_EQ(loaded.xyz_half, texture.xyz_half);
}
INSTANTIATE_TEST_SUITE_P(VersionsOneThroughSeven, HistoricalProject, testing::Range(1, 8));

TEST(ProjectCodec, MissingLampExtinctionRetainsHistoricalZeroIndependentlyOfNewSceneSeed) {
  SceneDocument fresh, loaded;
  EXPECT_FLOAT_EQ(fresh.lamp.extinction_per_km, 1);
  auto json = nlohmann::json::parse(SerializeGuiStateJson(fresh));
  json["lamp"].erase("extinction_per_km");
  ASSERT_TRUE(DeserializeGuiStateJson(json.dump(), loaded));
  EXPECT_FLOAT_EQ(loaded.lamp.extinction_per_km, 0);
  json["lamp"]["extinction_per_km"] = 0;
  ASSERT_TRUE(DeserializeGuiStateJson(json.dump(), loaded));
  EXPECT_FLOAT_EQ(loaded.lamp.extinction_per_km, 0);
  json.erase("lamp");
  ASSERT_TRUE(DeserializeGuiStateJson(json.dump(), loaded));
  EXPECT_FLOAT_EQ(loaded.lamp.extinction_per_km, 0);
}

TEST(ProjectCodec, ExclusiveColorsRequiresNewerReaderEvenWhenAllNatural) {
  CodecFile file;
  SceneDocument state;
  ASSERT_TRUE(DeserializeGuiStateJson(HistoricalJson(7), state));
  state.layers.at(0).entries.at(0).id = EntryId{ 41 };
  state.next_entry_id = 52;
  Json colors = Json::parse(R"({"assignment":"exclusive","classes":[
      {"created":9,"population":41,"color":[1,0,0]}, {"created":3,"population":41,"color":[0,1,0]}]})");
  auto check_roundtrip = [&] {
    ASSERT_TRUE(ReadExclusiveColors(state, colors));
    ASSERT_TRUE(SaveLmcFile(file.path, state, {}));
    std::ifstream in(file.path, std::ios::binary);
    uint32_t header[2]{};
    ASSERT_TRUE(in.read(reinterpret_cast<char*>(header), sizeof(header)));
    EXPECT_GT(header[1], 8u);  // The last pre-Colors reader rejects versions above 8.
    SceneDocument after;
    LmcTexture texture;
    ASSERT_TRUE(LoadLmcFile(file.path, after, texture));
    EXPECT_TRUE(after.exclusive_colors);
    EXPECT_EQ(after.raypath_color, state.raypath_color);
    EXPECT_EQ(after.layers.at(0).entries.at(0).id.value, 41u);
    EXPECT_EQ(after.NewEntryId().value, 52u);
  };
  check_roundtrip();
  colors["classes"].clear();
  check_roundtrip();
}

TEST(ProjectCodec, LampV8RetainsBothSourceBuffersAndInactiveBeamAndBounds) {
  CodecFile file;
  SceneDocument state;
  state.use_lamp = true;
  state.sun.altitude = 41;
  state.sun.custom_spectrum = { { 589, 2 } };  // Retained even under a preset.
  state.lamp.eye_height = 2.3f;
  state.lamp.radius = 0;
  state.lamp.beam_azimuth = 73;  // Retained even under Omni.
  state.lamp.has_z_max = false;
  state.lamp.z_max = 87;
  state.lamp.spectrum_index = kCustomSpectrumIndex;
  state.lamp.custom_spectrum = { { 555, 1 } };
  ASSERT_TRUE(SaveLmcFile(file.path, state, {}));
  std::ifstream in(file.path, std::ios::binary);
  uint32_t header[2]{};
  in.read(reinterpret_cast<char*>(header), sizeof(header));
  EXPECT_EQ(header[1], 8u);  // Older readers reject, rather than silently becoming Sun.
  SceneDocument after;
  LmcTexture texture;
  ASSERT_TRUE(LoadLmcFile(file.path, after, texture));
  EXPECT_TRUE(after.use_lamp);
  EXPECT_EQ(after.sun.custom_spectrum, state.sun.custom_spectrum);
  EXPECT_FLOAT_EQ(after.sun.altitude, 41);
  EXPECT_FLOAT_EQ(after.lamp.eye_height, 2.3f);
  EXPECT_FLOAT_EQ(after.lamp.radius, 0);
  EXPECT_FLOAT_EQ(after.lamp.beam_azimuth, 73);
  EXPECT_FLOAT_EQ(after.lamp.z_max, 87);
  EXPECT_EQ(after.lamp.custom_spectrum, state.lamp.custom_spectrum);
}

TEST(ProjectCodec, LampFollowIntentPersistsAndLegacyJsonKeepsFixedAngles) {
  CodecFile file;
  SceneDocument state;
  state.use_lamp = true;
  state.lamp.aim_at_observer = true;
  state.lamp.altitude = 30;
  state.lamp.distance = 2000;
  state.lamp.radius = 0.001234567f;
  UpdateLampAim(state.lamp);
  ASSERT_TRUE(SaveLmcFile(file.path, state, {}));
  SceneDocument after;
  LmcTexture texture;
  ASSERT_TRUE(LoadLmcFile(file.path, after, texture));
  EXPECT_TRUE(after.lamp.aim_at_observer);
  EXPECT_FLOAT_EQ(after.lamp.distance, 2000);
  EXPECT_FLOAT_EQ(after.lamp.radius, 0.001234567f);
  EXPECT_FLOAT_EQ(after.lamp.beam_tilt, 60);
  auto old = nlohmann::json::parse(SerializeGuiStateJson(after));
  old["lamp"].erase("aim_at_observer");
  ASSERT_TRUE(DeserializeGuiStateJson(old.dump(), after));
  EXPECT_FALSE(after.lamp.aim_at_observer);
  EXPECT_FLOAT_EQ(after.lamp.beam_tilt, 60);
  after.lamp.beam_enabled = true;
  after.lamp.aim_at_observer = true;
  after.lamp.beam_half_angle = 0.001234567f;
  ASSERT_TRUE(FindFieldSchema("lamp.aim_at_observer")->EditBool(after, false));
  ASSERT_TRUE(SaveLmcFile(file.path, after, {}));
  ASSERT_TRUE(LoadLmcFile(file.path, state, texture));
  EXPECT_FALSE(state.lamp.aim_at_observer);
  EXPECT_FLOAT_EQ(state.lamp.beam_tilt, 0);
  EXPECT_FLOAT_EQ(state.lamp.beam_azimuth, 0);
  EXPECT_FLOAT_EQ(state.lamp.beam_half_angle, 0.001234567f);
}

TEST(ProjectCodec, LegacyLampGroundReferenceDefaultsWithoutMovingPhysicalGeometry) {
  CodecFile file;
  Write(file, Container(8, 0, R"({"use_lamp":true,"lamp":{"altitude":-90,"distance":12,"radius":0,
    "z_min":-1.6,"z_max":28.4}})",
                        {}));
  SceneDocument scene;
  LmcTexture texture;
  ASSERT_TRUE(LoadLmcFile(file.path, scene, texture));
  EXPECT_FLOAT_EQ(scene.lamp.eye_height, 1.6f);
  EXPECT_FLOAT_EQ(scene.lamp.altitude, -90);
  EXPECT_FLOAT_EQ(scene.lamp.distance, 12);
  EXPECT_NEAR(ReadLampGroundCoordinates(scene.lamp).height, -10.4, 1e-6);
  auto json = Json::parse(SerializeGuiStateJson(scene));
  for (const auto& invalid : std::vector<Json>{ nullptr, true, "bad", 1e100 }) {
    json["lamp"]["eye_height"] = invalid;
    EXPECT_TRUE(DeserializeGuiStateJson(json.dump(), scene));
    EXPECT_FLOAT_EQ(scene.lamp.eye_height, 1.6f);
    EXPECT_FLOAT_EQ(scene.lamp.z_min, -1.6f);
  }
}

TEST(ProjectCodec, OmitsDraftRowsWithoutChangingLiveDocument) {
  SceneDocument document;
  document.crystals.emplace_back();
  document.filters.emplace_back();
  auto& filter = document.filters[0];
  filter.SetRaypath({ "3-5" });
  filter.param.push_back({ "3--5", {} });
  document.layers = { { 0, { { 0, 0, 42, true } } } };
  const auto encoded = Json::parse(SerializeGuiStateJson(document));
  EXPECT_EQ(encoded["layers"][0]["entries"][0]["filter"]["summands"], Json::array({ "3-5" }));
  EXPECT_EQ(filter.param.size(), 2u);
  filter.param = { { "entry:", {} } };
  EXPECT_FALSE(Json::parse(SerializeGuiStateJson(document))["layers"][0]["entries"][0].contains("filter"));
}
TEST(ProjectCodec, CorruptionLeavesPreviousDocumentUntouched) {
  CodecFile file;
  const auto good = Container(6, 0, HistoricalJson(6), {});
  auto expect_refused = [&](const std::vector<unsigned char>& bytes) {
    Write(file, bytes);
    SceneDocument state;
    state.sun.altitude = 73;
    LmcTexture texture;
    EXPECT_FALSE(LoadLmcFile(file.path, state, texture));
    EXPECT_FLOAT_EQ(state.sun.altitude, 73);
  };
  for (size_t length : { size_t{ 0 }, size_t{ 12 }, size_t{ 43 }, good.size() - 1 }) {
    expect_refused({ good.begin(), good.begin() + length });
  }
  auto bad = good;
  bad[0] = 0;
  expect_refused(bad);
  bad = good;
  bad[4] = 12;  // First unknown container version.
  expect_refused(bad);
  bad = good;
  bad[4] = 0;
  expect_refused(bad);
  expect_refused(Container(6, 1, HistoricalJson(6), {}));
  expect_refused(Container(6, 1, HistoricalJson(6), { 1, 2, 3 }));
  expect_refused(Container(6, 11, HistoricalJson(6), std::vector<unsigned char>(32, 0)));
  expect_refused(Container(6, 0, "not json", {}));
  // Valid JSON with the wrong schema must also fail atomically, not throw through the GUI.
  expect_refused(Container(6, 0, R"({"layers":[5]})", {}));
  expect_refused(Container(6, 0, R"({"renderer":{"fov":[]}})", {}));
  bad = good;
  const uint64_t impossible_size = std::numeric_limits<uint64_t>::max();
  std::memcpy(bad.data() + 20, &impossible_size, sizeof(impossible_size));
  expect_refused(bad);
}
TEST(ProjectCodec, MigratesLegacyViewsAndClampsBackgroundAtDocumentBoundary) {
  SceneDocument state;
  ASSERT_TRUE(DeserializeGuiStateJson(R"({"renderers":[{"lens_type":"rectangular"}],
    "overlay_horizon":true,"overlay_zenith_nadir_line":true,
    "overlay_view_dist_section_open":true,"bg_scale":0,"bg_offset_x":99})",
                                      state));
  EXPECT_TRUE(state.show_horizon_line);
  EXPECT_TRUE(state.show_horizon_label);
  EXPECT_TRUE(state.markers[0].show);
  EXPECT_TRUE(state.markers[1].show);
  EXPECT_FALSE(state.markers[2].show);
  EXPECT_TRUE(state.angular_dist_section_open);
  EXPECT_FLOAT_EQ(state.bg_scale, 0.2f);
  EXPECT_FLOAT_EQ(state.bg_offset_x, 2);
  EXPECT_EQ(state.renderer.lens_type, kLensTypeRectangular);
}
}  // namespace
}  // namespace lumice::gui
