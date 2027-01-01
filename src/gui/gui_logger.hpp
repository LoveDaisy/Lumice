#ifndef LUMICE_GUI_LOGGER_HPP
#define LUMICE_GUI_LOGGER_HPP

#include <spdlog/spdlog.h>

#include <memory>
#include <string>

#include "presenter/client_logger.hpp"

namespace lumice::gui {

// Replace the GUI logger's sinks (call during initialization, before multi-threaded use).
inline void SetGuiLoggerSinks(std::vector<spdlog::sink_ptr> sinks) {
  GetGuiLogger().sinks() = std::move(sinks);
}

// Install the ring buffer, stderr and inert file sink before GLFW / GL / ImGui initialization so startup
// failures remain diagnosable. On Windows call after the console state has been finalized.
void InstallEarlyGuiSinks();

// Configure the initially disabled file sink after the process user-config source is set.
// Uses the active config directory; no active directory means a unique temporary directory on
// first enable. This call never opens a log file. Call once after InstallEarlyGuiSinks().
void ConfigureGuiFileLogging();

struct GuiFileLogStatus {
  bool enabled = false;
  std::string path;
  std::string error;
};

// Lazily open in append mode. Disabling flushes and closes; re-enabling keeps the same path and
// previous contents. Failure leaves logging off with a diagnostic, never a fallback destination.
// The sink list stays fixed while worker threads and the periodic flusher use it.
bool SetGuiFileLogging(bool enabled);
GuiFileLogStatus GetGuiFileLogStatus();

inline void SetGuiLogLevel(spdlog::level::level_enum level) {
  GetGuiLogger().set_level(level);
}

}  // namespace lumice::gui

#endif  // LUMICE_GUI_LOGGER_HPP
