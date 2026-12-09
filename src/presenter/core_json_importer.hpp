#pragma once
#include <string>
#include <vector>

#include "presenter/scene_document.hpp"
namespace lumice::gui {
// Diagnostics belong to the import result; the GUI chooses how to display them.
// All-or-nothing on the document, including malformed typed JSON values.
bool DeserializeFromJson(const std::string& json, SceneDocument& state);
std::vector<std::string> TakeDocumentLoadNotices();
}  // namespace lumice::gui
