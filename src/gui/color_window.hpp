#pragma once

#include "gui/gui_state.hpp"
#include "presenter/color_class_presenter.hpp"

namespace lumice::gui {

// Widgets mutate the document only. Frame-tail reconciliation owns all effects.
void RenderColorWindow(GuiState& state, LUMICE_Server* server);
void ResetColorWindowView();
const char* ColorsDisabledReason(const GuiState& state, bool no_visible_match);
void ResetColorsWorkspace();
void RenderColorsWorkspace(GuiState& state);
void DrawHaloColor(GuiState& state, EntryId id, bool label);
// On a deferred/failed push, leave the reconciler baseline unchanged so the next frame retries.
// The poller wake refreshes display data only: never a restart or epoch reset.
bool PushDisplayState(const SceneDocument& state, LUMICE_Server* server);
std::string FormatColorRefLayerLabel(const GuiState& state, const ColorClassRefConfig& ref);
std::string FormatColorRefCrystalLabel(const GuiState& state, const ColorClassRefConfig& ref);
const char* CrystalDisplayName(const GuiState& state, int pool_id);

inline constexpr const char* kColorsAfterAnalyze = "Run again to apply colors after Analyze.";
inline constexpr float kSignalPollIntervalSec = 0.5f;
// Shared, epoch/server-keyed 500 ms signal cache; unknown new slots default to non-warning.
std::vector<int> RefreshColorClassSignals(const GuiState& state, LUMICE_Server* server);
void PollColorClassSignal(const GuiState& state, LUMICE_Server* server, std::vector<int>& out_flags);
void GetColorClassSignalCacheKeysForTest(LUMICE_Server** server_out, uint64_t* epoch_out, size_t* flags_size_out,
                                         float* last_poll_time_out);
void ResetColorClassSignalCache();
void ResetAssignmentSamples();

inline constexpr const char* kColorsDisabledPrintModeTooltip =
    "Print mode lays one neutral ink, so there is no hue left to tell the color classes apart.\n"
    "The colored composite is not produced while Mode is Print. Your color classes are kept --\n"
    "switch Mode back to Screen to see them again.";

inline constexpr const char* kColorsDisabledChannelBrTooltip =
    "The Channel B-R display reads blue minus red off the natural colours of the light, so the\n"
    "colored composite is not shown while it is on. Your color classes are kept -- switch the\n"
    "preview's top-right control back to Normal to see them again.";

inline constexpr const char* kColorsDisabledNoMatchTooltip =
    "No visible color class currently matches any rays -- the composite would be empty.\n"
    "Either no rays match any configured class (a physical filter may be blocking them,\n"
    "or the last run produced no matching data), or every matching class is currently\n"
    "hidden. Re-run, adjust the color classes, or make a matching class visible.";

}  // namespace lumice::gui
