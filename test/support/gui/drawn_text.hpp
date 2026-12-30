#pragma once

#include <cfloat>
#include <string>

#include "imgui_internal.h"

namespace lumice::test {
// Decode submitted font quads independently of the status-message builder; spaces emit no quad.
inline std::string DrawnAscii(const ImDrawList& draw, ImRect rect = ImRect(-FLT_MAX, -FLT_MAX, FLT_MAX, FLT_MAX)) {
  std::string text;
  const auto* font = ImGui::GetFont();
  for (int i = 0; i + 3 < draw.VtxBuffer.Size; ++i) {
    const auto& a = draw.VtxBuffer[i];
    const auto& c = draw.VtxBuffer[i + 2];
    if (!rect.Contains(a.pos) || !rect.Contains(c.pos)) {
      continue;
    }
    for (const auto& glyph : font->Glyphs) {
      if (glyph.Codepoint > 32 && glyph.Codepoint < 127 && a.uv.x == glyph.U0 && a.uv.y == glyph.V0 &&
          c.uv.x == glyph.U1 && c.uv.y == glyph.V1) {
        text += static_cast<char>(glyph.Codepoint);
        i += 3;
        break;
      }
    }
  }
  return text;
}
}  // namespace lumice::test
