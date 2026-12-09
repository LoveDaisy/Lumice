#pragma once

#include "presenter/scene_document.hpp"

namespace lumice::gui {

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

 private:
  void Created(EntryId id);
  SceneDocument& document_;
  EntryEditorSession& session_;
  DocumentOps ops_;
};

}  // namespace lumice::gui
