#pragma once

#include <unordered_map>

#include "include/lumice_editor.h"
#include "presenter/axis_presets.hpp"

// Text is borrowed from the document each frame; only blank-row affordances and keyboard
// identities survive here. No crystal, axis, filter metadata or authored text is mirrored.
namespace lumice::gui {
struct FilterRowIdentity {
  uint64_t uid = 0;
  uint64_t source_uid = UINT64_MAX;
  std::optional<size_t> document_row;
  FilterParticipation blank{};
};
struct FilterRowEdit {
  uint64_t uid = 0;
  uint64_t source_uid = UINT64_MAX;
  std::string text;
  FilterParticipation participation{};
};
struct EntryEditorView {
  std::optional<EntryId> entry;
  std::vector<FilterRowIdentity> rows;
  size_t document_rows = 0;
  uint64_t next_row_uid = 0;
  std::unordered_map<int, AxisPresetMemorySlots> axis_memory;
};
struct EquivalentRow {
  std::string path, residual;
  size_t begin = 0, end = 0;
  bool endpoints = false;
};
EquivalentRow DescribeEquivalentRow(const std::string& text, LUMICE_CrystalKind kind);
inline constexpr size_t kMaxSummandRows = 256;
inline constexpr size_t kFilterTextCapacity = 256;
inline bool AtSummandRowCap(size_t count) {
  return count >= kMaxSummandRows;
}
struct EquivalentExpansion {
  std::vector<std::string> paths;
  std::vector<bool> covered_by_pbd;
  bool available = false;
  bool overflow = false;
};
EquivalentExpansion ExpandEquivalentPaths(const LUMICE_CrystalParam& crystal, const std::string& path, unsigned flags,
                                          int symmetry);
const char* EquivalentInsertionRefusal(size_t row_count, const std::vector<std::string>& additions, bool overflow);
bool HasEquivalentPath(const SumOfProducts& rows, const std::string& path, LUMICE_CrystalKind kind);
std::string LiteralPathText(const std::vector<int>& faces);
std::string ReplaceEquivalentPath(const std::string& text, const EquivalentRow& row, const std::string& path);
}  // namespace lumice::gui

namespace lumice::gui {

// Editing follows solver participation without changing the document's shared pools.
bool ScatteringLayerEditable(const SceneDocument& document, int layer_index);
bool ScatteringSequenceEditable(const SceneDocument& document);
inline constexpr const char* kLampScatteringHelp =
    "Lamp currently uses only the first scattering layer and ignores continuation probability. "
    "Layers, links and probabilities are preserved. Switch back to Sun to edit them.";

// All entry mutations act on identity. Positions are resolved only at the operation boundary.
class DocumentOps {
 public:
  explicit DocumentOps(SceneDocument& document) : document_(document) { document_.EnsureEntityIds(); }
  EntryId AddEntry(LayerId layer, CrystalConfig crystal = {});
  bool DeleteEntry(EntryId entry);
  bool ReorderEntry(EntryId entry, int destination);
  std::optional<EntryId> CloneEntry(EntryId source);
  bool LinkEntry(EntryId target, EntryId source);
  bool UnlinkEntry(EntryId entry);
  int SharingCount(EntryId entry) const;

 private:
  SceneDocument& document_;
};

class EntryEditorPresenter {
 public:
  EntryEditorPresenter(SceneDocument& document, EntryEditorSession& session)
      : document_(document), session_(session), ops_(document) {}
  bool Select(EntryId entry);
  EntryId AddEntry(LayerId layer, CrystalConfig crystal = {});
  bool DeleteEntry(EntryId entry);
  bool ReorderEntry(EntryId entry, int destination) { return ops_.ReorderEntry(entry, destination); }
  std::optional<EntryId> DuplicateEntry(EntryId source);
  bool LinkEntry(EntryId target, EntryId source) { return ops_.LinkEntry(target, source); }
  bool UnlinkEntry(EntryId entry) { return ops_.UnlinkEntry(entry); }
  const EntryCard* ActiveEntry() const;
  EntryCard* ActiveEntry();
  CrystalConfig* ActiveCrystal();
  const FilterConfig* ActiveFilter() const;
  void SetFilter(FilterConfig filter);
  void RemoveFilter();
  bool SetEnabled(EntryId id, bool enabled);
  bool SetProportion(EntryId id, float proportion);
  void ResetShape();
  bool SetShapeScalar(int slot, ShapeDist value);
  bool SetAxis(int slot, AxisDist value);
  bool ChooseAxisPreset(AxisPreset target, const std::optional<AxisTriple>& definition, EntryEditorView& view);
  void ResetAxis(const AxisTriple& definition);
  std::vector<FilterRowEdit> FilterRows(EntryEditorView& view) const;
  void EditFilterRows(const std::vector<FilterRowEdit>& rows, EntryEditorView& view);

 private:
  void Created(EntryId id);
  SceneDocument& document_;
  EntryEditorSession& session_;
  DocumentOps ops_;
};

}  // namespace lumice::gui
