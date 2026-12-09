#include "gui/file_dialogs.hpp"

#include <nfd.h>
#include <stb_image_write.h>

#include <fstream>

#include "gui/annotation_anchors.hpp"
#include "gui/app.hpp"
#include "gui/export_fbo_renderer.hpp"
#include "gui/gl_capture.hpp"
#include "gui/gui_logger.hpp"
#include "gui/preview_renderer.hpp"
#include "util/path_utils.hpp"
namespace lumice::gui {
// ========== Export Preview ==========

// Shared PNG writer: takes an RGBA8 top-down buffer and writes it as a PNG file.
// Centralizes stbi_write_png so callers (this module, app.cpp DoExportPreviewPng)
// share one error-handling convention.
[[nodiscard]] bool WriteRgbaBufferToPng(const std::filesystem::path& path, int w, int h,
                                        const std::vector<unsigned char>& rgba) {
  if (path.empty() || w <= 0 || h <= 0 || rgba.size() != static_cast<size_t>(w) * static_cast<size_t>(h) * 4) {
    return false;
  }
  auto u8path = path.u8string();
  return stbi_write_png(u8path.c_str(), w, h, 4, rgba.data(), w * 4) != 0;
}

// Thin wrapper over RenderExportToRgba: kept for binary-compatible callers in
// test/gui/ — functional/test_export.cpp and visual/test_preview_pixels.cpp call
// it directly, and functional/test_background_overlay.cpp reaches it through the
// shared RequestAndWaitPreviewExport helper in test/gui/test_gui_main.cpp.
// Consolidated with the overlay path in DoExportPreviewPng — the FBO+renderer
// logic lives once, in export_fbo_renderer.cpp.
bool ExportPreviewPng(const std::filesystem::path& path, PreviewRenderer& renderer, const PreviewViewport& vp) {
  if (vp.vp_w <= 0 || vp.vp_h <= 0 || !renderer.HasTexture()) {
    return false;
  }
  PreviewParams params = vp.params;
  // The curve definitions the shader evaluates (level lists, reference direction) are inherited
  // from the live preview's params unchanged: they describe the sky, not a canvas. The marker
  // positions are NOT — they are SCREEN COORDINATES, so a position inherited from vp.params was
  // measured against the live preview's viewport and would put the ring at the wrong place on any
  // export whose canvas differs. Ask core again AT THIS CANVAS. Its own AnnotationAnchors rather
  // than the preview's, for the same reason: a different canvas is a different answer.
  if (AnyMarkerRequested(g_state)) {
    static AnnotationAnchors export_anchors;
    export_anchors.Compute(
        MakeAnnotationViewKey(AnnotationAnchorRequestFor(g_state, g_state.renderer), vp.vp_w, vp.vp_h));
    for (int i = 0; i < LUMICE_ANNOTATION_MARKER_COUNT; ++i) {
      const AnnotationAnchors::Point p =
          g_state.markers[i].show ? export_anchors.MarkerPoint(i) : AnnotationAnchors::Point{};
      CanvasPointToShaderScreenPos(p, g_state.renderer.lens_type, vp.vp_w, vp.vp_h,
                                   params.overlay.marker_screen_pos[i].data());
    }
  } else {
    // The inherited positions are the preview's. Sentinel every slot rather than draw rings at
    // coordinates this canvas never produced. Unconditional, where this used to be gated on the
    // markers being on: writing the sentinel is what "off" MEANS in this struct, so the gate would
    // only be an opportunity to leave a stale position behind.
    params.overlay.marker_screen_pos = MakeAllSentinelMarkerPositions();
  }
  auto rgba = RenderExportToRgba(renderer, params, vp.vp_w, vp.vp_h);
  if (rgba.empty()) {
    return false;
  }
  return WriteRgbaBufferToPng(path, vp.vp_w, vp.vp_h, rgba);
}


// ========== Text exports (config JSON, analysis CSV) ==========

bool WriteTextFile(const std::filesystem::path& path, const std::string& text) {
  if (path.empty()) {
    return false;
  }
  std::ofstream out(path);
  if (!out.is_open()) {
    return false;
  }
  out << text;
  // Complete the write BEFORE reporting success: the tail of a small text
  // often still sits in the stream buffer past `out << text`, and the errors
  // that live at write-back time — disk full, quota, a size limit — surface
  // only at flush/close, when `good()` on an open stream can no longer see
  // them. A caller that trusted this return could report an export that the
  // user received as a truncated file, so the close itself is part of the
  // verdict.
  out.close();
  return out.good();
}

bool ExportConfigJson(const std::filesystem::path& path, const std::string& json_str) {
  return WriteTextFile(path, json_str);
}

bool ExportAnalysisResultsCsv(const std::filesystem::path& path, const std::string& csv) {
  return WriteTextFile(path, csv);
}

bool ExportDiagnosticsJson(const std::filesystem::path& path, const std::string& json_str) {
  return WriteTextFile(path, json_str);
}

bool TextExportNeedsOverwriteConfirm(const std::filesystem::path& path) {
  if (path.empty()) {
    return false;  // nothing to overwrite; ExportConfigJson refuses this path anyway
  }
  std::error_code ec;
  // The non-throwing overload: an unreadable parent directory must not take the app down, and
  // "cannot tell" is answered as "nothing there" — the export that follows fails on its own and
  // reports that, which is a better outcome than a confirmation prompt for a write that cannot
  // happen.
  return std::filesystem::is_regular_file(path, ec);
}

// ========== File Dialogs ==========

namespace {
std::filesystem::path FileDialog(bool save, const char* label, const char* extensions, const char* filename = nullptr,
                                 bool projects = false) {
  NFD_Init();
  nfdchar_t* out_path = nullptr;
  nfdfilteritem_t filter{ label, extensions };
  nfdfilteritem_t project_filters[2] = { { "Lumice", "lmc" }, { "JSON Config", "json" } };
  const auto result = save ? NFD_SaveDialog(&out_path, &filter, 1, nullptr, filename) :
                             NFD_OpenDialog(&out_path, projects ? project_filters : &filter, projects ? 2 : 1, nullptr);
  std::filesystem::path path;
  if (result == NFD_OKAY && out_path) {
    path = PathFromU8(out_path);
    NFD_FreePath(out_path);
  }
  NFD_Quit();
  return path;
}
}  // namespace
std::filesystem::path ShowOpenDialog() {
  return FileDialog(false, "Lumice", "lmc", nullptr, true);
}
std::filesystem::path ShowSaveDialog() {
  return FileDialog(true, "Lumice", "lmc", "project.lmc");
}
std::filesystem::path ShowExportPngDialog() {
  return FileDialog(true, "PNG Image", "png", "preview.png");
}
std::filesystem::path ShowExportDualFisheyeEqualAreaDialog() {
  return FileDialog(true, "PNG Image", "png", "dual_fisheye_equal_area.png");
}
std::filesystem::path ShowExportEquirectangularDialog() {
  return FileDialog(true, "PNG Image", "png", "equirectangular.png");
}
std::filesystem::path ShowExportJsonDialog() {
  return FileDialog(true, "JSON Config", "json", "config.json");
}
std::filesystem::path ShowExportCsvDialog() {
  return FileDialog(true, "CSV", "csv", "raypath_analysis.csv");
}
std::filesystem::path ShowExportDiagnosticsDialog() {
  return FileDialog(true, "JSON", "json", "lumice_diagnostics.json");
}
std::filesystem::path ShowOpenImageDialog() {
  return FileDialog(false, "Images", "png,jpg,jpeg,bmp");
}
}  // namespace lumice::gui
