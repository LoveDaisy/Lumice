#pragma once
#include "presenter/scene_document.hpp"
namespace lumice::gui {
struct DocumentValidation {
  enum State { kValid, kIncomplete, kInvalid };
  State state;
  std::string message;
};
enum class DocumentMillerState { kValid, kNoCone, kIncomplete, kInvalid };
DocumentValidation ValidateDocumentSummand(const std::string& text);
std::vector<Factor> ParseDocumentSummand(const std::string& text);
std::string FormatDocumentSummand(const std::vector<Factor>& factors);
std::string MigrateDocumentComma(const std::string& text);
SumOfProducts DocumentLegacyRaypath(const RaypathParams& params);
SumOfProducts DocumentLegacyEntryExit(const EntryExitParams& params);
const char* DocumentShapeKey(CrystalType kind, int slot);
const char* DocumentAxisKey(int slot);
const char* DocumentWedgeKey(bool upper);
const char* DocumentIndicesKey(bool upper);
void ConvertDocumentMiller(int h, int k, int l, int count, DocumentMillerState* state, float* angle, int* invalid);
const char* ProjectWriterVersion();
}  // namespace lumice::gui
