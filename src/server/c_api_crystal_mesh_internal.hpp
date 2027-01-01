#pragma once
#include "core/crystal.hpp"
#include "include/lumice_editor.h"
namespace lumice {
// Export saved geometry without sampling a replacement crystal.
LUMICE_ErrorCode ExportCrystalMesh(const CrystalGeom& geometry, LUMICE_CrystalMesh* out);
}  // namespace lumice
