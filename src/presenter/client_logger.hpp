#pragma once
#include <spdlog/spdlog.h>

#include <memory>

#include "util/spdlog_levels.hpp"
// The frontend and headless presenters share one diagnostic channel. The engine's
// logger is a separate owner, especially when loaded through a shared library.
namespace lumice::gui {
// GUI-side log pattern. Use '%*' (our custom flag) instead of '%L' for level tag.
constexpr const char* kGuiLogPattern = "%Y-%m-%d %H:%M:%S.%e [%*] %v";

// GUI-side logger singleton — completely independent from Core's logger.
// Core logs are received via LUMICE_SetLogCallback(), not through shared spdlog instances.
inline spdlog::logger& GetGuiLogger() {
  static auto logger = []() {
    auto l = spdlog::default_logger()->clone("GUI");
    l->set_formatter(lumice::CreateLumiceFormatter(kGuiLogPattern));
    l->set_level(spdlog::level::warn);  // = our info (see spdlog_levels.hpp)
    // Register so spdlog::flush_every() can flush this logger's file sink.
    spdlog::register_logger(l);
    return l;
  }();
  return *logger;
}


}  // namespace lumice::gui

// GUI-side log macros. Note: spdlog macro names don't match our level names
// due to the remapping. See spdlog_levels.hpp for the mapping.
#define GUI_LOG_TRACE(...) SPDLOG_LOGGER_TRACE(&lumice::gui::GetGuiLogger(), __VA_ARGS__)
#define GUI_LOG_DEBUG(...) SPDLOG_LOGGER_DEBUG(&lumice::gui::GetGuiLogger(), __VA_ARGS__)
#define GUI_LOG_VERBOSE(...) SPDLOG_LOGGER_INFO(&lumice::gui::GetGuiLogger(), __VA_ARGS__)
#define GUI_LOG_INFO(...) SPDLOG_LOGGER_WARN(&lumice::gui::GetGuiLogger(), __VA_ARGS__)
#define GUI_LOG_WARNING(...) SPDLOG_LOGGER_ERROR(&lumice::gui::GetGuiLogger(), __VA_ARGS__)
#define GUI_LOG_ERROR(...) SPDLOG_LOGGER_CRITICAL(&lumice::gui::GetGuiLogger(), __VA_ARGS__)
