#include "presenter/entry_editor_presenter.hpp"

namespace lumice::gui {

EntryId DocumentOps::AddEntry(LayerId layer_id, CrystalConfig crystal) {
  for (auto& layer : document_.layers) {
    if (layer.id == layer_id) {
      EntryCard entry;
      entry.id = document_.NewEntryId();
      entry.crystal_id = static_cast<int>(document_.crystals.Insert(std::move(crystal)).value);
      layer.entries.push_back(entry);
      return entry.id;
    }
  }
  return EntryId{};
}

bool DocumentOps::DeleteEntry(EntryId id) {
  const auto p = document_.Locate(id);
  if (p.layer_idx < 0) {
    return false;
  }
  auto& entries = document_.layers[p.layer_idx].entries;
  if (entries.size() <= 1) {
    return false;
  }
  entries.erase(entries.begin() + p.entry_idx);
  return true;
}

bool DocumentOps::ReorderEntry(EntryId id, int destination) {
  const auto p = document_.Locate(id);
  if (p.layer_idx < 0) {
    return false;
  }
  auto& entries = document_.layers[p.layer_idx].entries;
  if (destination < 0 || destination >= static_cast<int>(entries.size()) || destination == p.entry_idx) {
    return false;
  }
  if (destination > p.entry_idx) {
    std::rotate(entries.begin() + p.entry_idx, entries.begin() + p.entry_idx + 1, entries.begin() + destination + 1);
  } else {
    std::rotate(entries.begin() + destination, entries.begin() + p.entry_idx, entries.begin() + p.entry_idx + 1);
  }
  return true;
}

std::optional<EntryId> DocumentOps::CloneEntry(EntryId source) {
  const auto p = document_.Locate(source);
  if (p.layer_idx < 0) {
    return std::nullopt;
  }
  EntryCard copy = *document_.Find(source);
  // Snapshot every value before mutating either collection.
  const auto crystal = document_.crystals[copy.crystal_id];
  const auto filter = copy.filter_id ? std::optional<FilterConfig>{ document_.filters[*copy.filter_id] } : std::nullopt;
  copy.id = document_.NewEntryId();
  copy.crystal_id = static_cast<int>(document_.crystals.Insert(crystal).value);
  if (filter) {
    copy.filter_id = static_cast<int>(document_.filters.Insert(*filter).value);
  }
  auto& entries = document_.layers[p.layer_idx].entries;
  entries.insert(entries.begin() + p.entry_idx + 1, copy);
  return copy.id;
}

int DocumentOps::SharingCount(EntryId id) const {
  const auto* entry = document_.Find(id);
  if (!entry) {
    return 0;
  }
  int count = 0;
  for (const auto& layer : document_.layers) {
    for (const auto& other : layer.entries) {
      count += entry->crystal_id == other.crystal_id && entry->filter_id == other.filter_id;
    }
  }
  return count;
}

bool DocumentOps::LinkEntry(EntryId target, EntryId source) {
  auto* dst = document_.Find(target);
  const auto* src = document_.Find(source);
  if (!dst || !src || (dst->crystal_id == src->crystal_id && dst->filter_id == src->filter_id)) {
    return false;
  }
  dst->crystal_id = src->crystal_id;
  dst->filter_id = src->filter_id;
  return true;
}

bool DocumentOps::UnlinkEntry(EntryId id) {
  if (SharingCount(id) < 2) {
    return false;
  }
  auto& entry = *document_.Find(id);
  const auto crystal = document_.crystals[entry.crystal_id];
  const auto filter =
      entry.filter_id ? std::optional<FilterConfig>{ document_.filters[*entry.filter_id] } : std::nullopt;
  entry.crystal_id = static_cast<int>(document_.crystals.Insert(crystal).value);
  if (filter) {
    entry.filter_id = static_cast<int>(document_.filters.Insert(*filter).value);
  }
  return true;
}

bool EntryEditorPresenter::Select(EntryId id) {
  if (!document_.Find(id)) {
    return false;
  }
  session_.active_entry = id;
  return true;
}

void EntryEditorPresenter::Created(EntryId id) {
  session_.active_entry = id;
  session_.last_created_entry = id;
  ++session_.created_entry_seq;
}

EntryId EntryEditorPresenter::AddEntry(LayerId layer, CrystalConfig crystal) {
  const auto id = ops_.AddEntry(layer, std::move(crystal));
  if (id.value != 0) {
    Created(id);
  }
  return id;
}

std::optional<EntryId> EntryEditorPresenter::DuplicateEntry(EntryId source) {
  const auto id = ops_.CloneEntry(source);
  if (id) {
    Created(*id);
  }
  return id;
}

bool EntryEditorPresenter::DeleteEntry(EntryId id) {
  const auto p = document_.Locate(id);
  if (!ops_.DeleteEntry(id)) {
    return false;
  }
  if (session_.active_entry == id) {
    const auto& entries = document_.layers[p.layer_idx].entries;
    session_.active_entry = entries[std::min(static_cast<size_t>(p.entry_idx), entries.size() - 1)].id;
  }
  if (session_.pick_link_source == id) {
    session_.pick_link_source.reset();
  }
  return true;
}

const EntryCard* EntryEditorPresenter::ActiveEntry() const {
  return session_.active_entry ? document_.Find(*session_.active_entry) : nullptr;
}

}  // namespace lumice::gui
