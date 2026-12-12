#include "gui/spectrum_window.hpp"

#include <cfloat>

#include "gui/components/controls.hpp"
#include "gui/components/window_shell.hpp"
#include "gui/edit_modal_rules.hpp"

namespace lumice::gui {
namespace {
components::FloatingWindowState window;
std::vector<WlWeight> UniformProbes() {
  std::vector<WlWeight> out;
  for (int i = 0; i < 9; ++i) {
    out.push_back({ 400.0f + i * 40.0f, 1.0f });
  }
  return out;
}
}  // namespace

bool DrawSpectrumEditor(LightSpectrum& spectrum) {
  auto& probes = spectrum.custom_spectrum;
  bool changed = false;
  int remove = -1;
  const components::FieldLayout leading{ components::LabelPlacement::kLeading };
  const components::Column columns[]{ { "wavelength", "", ImGuiTableColumnFlags_WidthStretch, 1.2f },
                                      { "weight", "" },
                                      { "remove", "", ImGuiTableColumnFlags_WidthFixed, 80 } };
  components::DrawRecords("spectrum_rows", { columns, 3 }, { false }, [&](components::RowCells& rows) {
    for (size_t i = 0; i < probes.size(); ++i) {
      rows.Row(std::to_string(i).c_str(), [&](components::RowCells& row) {
        row.Cell("wavelength", [&] {
          components::ScalarSpec spec{ "nm",
                                       kSpectrumWavelengthMinNm,
                                       kSpectrumWavelengthMaxNm,
                                       "%.1f",
                                       SliderScale::kLinear,
                                       true,
                                       nullptr,
                                       nullptr,
                                       leading,
                                       true };
          if (auto edit = components::DrawDomainScalar("wl", spec, probes[i].wavelength)) {
            probes[i].wavelength = *edit;
            changed = true;
          }
        });
        row.Cell("weight", [&] {
          components::ScalarSpec spec{ "Weight", 0,       FLT_MAX, "%.3f",  SliderScale::kLinear,
                                       true,     nullptr, nullptr, leading, true };
          if (auto edit = components::DrawDomainScalar("wt", spec, probes[i].weight)) {
            probes[i].weight = *edit;
            changed = true;
          }
        });
        row.Cell("remove", [&] {
          const components::Command command{ "remove", "Remove", nullptr, probes.size() > 1,
                                             "A custom spectrum needs at least one probe." };
          if (components::DrawCommands("row", { &command, 1 }))
            remove = static_cast<int>(i);
        });
      });
    }
  });
  if (remove >= 0) {
    probes.erase(probes.begin() + remove);
    changed = true;
  }
  const components::Command commands[]{ { "add", "Add probe", nullptr,
                                          !AtSpectrumRowCap(static_cast<int>(probes.size())),
                                          "Spectrum probe limit reached." },
                                        { "seed", "Seed uniform probes" },
                                        { "clear", "Clear to one probe" } };
  components::CommandLayout commands_layout;
  commands_layout.wrap_width = 420;
  if (auto action = components::DrawCommands("spectrum_commands", { commands, 3 }, commands_layout)) {
    if (*action == "add") {
      const float wavelength = probes.empty() ? 550 : ClampSpectrumWavelengthNm(probes.back().wavelength + 40);
      probes.push_back({ wavelength, 1 });
    } else if (*action == "seed") {
      probes = UniformProbes();
    } else {
      probes = { { 550, 1 } };
    }
    changed = true;
  }
  if (changed) {
    spectrum.spectrum_index = kCustomSpectrumIndex;
  }
  ImGui::TextDisabled("%d / %d probes", static_cast<int>(probes.size()), kSpectrumHardMax);
  if (probes.size() > kSpectrumSoftWarnCount) {
    ImGui::TextWrapped("Many wavelengths increase sampling noise per wavelength.");
  }
  return changed;
}

void OpenSpectrumWindow(GuiState& state) {
  if (ActiveSpectrum(state).custom_spectrum.empty()) {
    ActiveSpectrum(state).custom_spectrum = UniformProbes();
  }
  ActiveSpectrum(state).spectrum_index = kCustomSpectrumIndex;
  state.spectrum_window_open = true;
}
void RenderSpectrumWindow(GuiState& state) {
  if (!state.spectrum_window_open) {
    return;
  }
  components::WindowSpec spec;
  spec.default_size = { 460, 560 };
  spec.min_size = { 380, 260 };
  components::DrawFloatingWindow("Spectrum", "Custom Spectrum", &state.spectrum_window_open, spec, window, [&] {
    ImGui::TextWrapped("Discrete wavelength probes. Changes apply immediately.");
    ImGui::Separator();
    DrawSpectrumEditor(state);
  });
}
void ResetSpectrumWindowState() {
  window = {};
}
}  // namespace lumice::gui
