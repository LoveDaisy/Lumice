#pragma once
#include <filesystem>
#include <string>
#include <vector>
namespace lumice::gui {
class PreviewRenderer;
struct PreviewViewport;
// Export preview as PNG (renders via FBO, must be called on GL thread).
// Thin wrapper over RenderExportToRgba + WriteRgbaBufferToPng.
bool ExportPreviewPng(const std::filesystem::path& path, PreviewRenderer& renderer, const PreviewViewport& vp);

// Write an already-rendered RGBA8 top-down buffer to disk as a PNG.
// Shared by ExportPreviewPng and DoExportPreviewPng so PNG I/O lives in one place.
[[nodiscard]] bool WriteRgbaBufferToPng(const std::filesystem::path& path, int w, int h,
                                        const std::vector<unsigned char>& rgba);

// Write `text` to `path` as-is (no BOM, no newline translation beyond the platform's). The one
// text-writing primitive both exports below share; false on an empty path or a write that did not
// complete.
[[nodiscard]] bool WriteTextFile(const std::filesystem::path& path, const std::string& text);

// Export configuration as JSON (CLI-compatible format)
bool ExportConfigJson(const std::filesystem::path& path, const std::string& json_str);

// Write the presenter's frozen AnalysisList CSV; this function owns only the disk write.
[[nodiscard]] bool ExportAnalysisResultsCsv(const std::filesystem::path& path, const std::string& csv);

// Write the diagnostics report JSON to `path`. Same on-disk contract as
// ExportConfigJson: a full-file write of the caller-frozen text, refusing
// nothing (the overwrite decision was made before this call).
[[nodiscard]] bool ExportDiagnosticsJson(const std::filesystem::path& path, const std::string& json_str);

// Must a text export to `path` be confirmed by the user first? True iff something is already
// there to lose — the export is a full overwrite, and what it writes is the GUI's own
// re-emission, which carries only what the GUI can express. Overwriting the very document that
// was imported is the case the ruling is about, but the harm ("a file you did not write is now
// the GUI's lossy view of it") is the same for any existing target, and answering the narrower
// question would mean carrying a "where did this document come from" field for nothing else.
// Both full-file text exports share it — the config JSON and the diagnostics report
// — the ruling's scope is the overwrite, not the
// payload.
//
// Pure, and separate from the dialog wrapper for the same reason BuildExportJsonOrWarn is: the
// decision is testable, the file dialog is not.
bool TextExportNeedsOverwriteConfirm(const std::filesystem::path& path);

// File dialog wrappers (return empty path on cancel)
std::filesystem::path ShowOpenDialog();
std::filesystem::path ShowOpenImageDialog();
std::filesystem::path ShowSaveDialog();
std::filesystem::path ShowExportPngDialog();
std::filesystem::path ShowExportDualFisheyeEqualAreaDialog();
std::filesystem::path ShowExportEquirectangularDialog();
std::filesystem::path ShowExportJsonDialog();
std::filesystem::path ShowExportCsvDialog();
std::filesystem::path ShowExportDiagnosticsDialog();

}  // namespace lumice::gui
