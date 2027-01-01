#include "gui/gui_logger.hpp"

#include <spdlog/sinks/base_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>

#include <cerrno>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

#include "gui/app.hpp"
#include "gui/log_sink.hpp"
#include "gui/user_defaults.hpp"

namespace lumice::gui {

namespace {

// The outer mutex protects both file lifetime and status while spdlog's periodic flusher and
// producer threads run. Never mutate the logger's sink vector from the File checkbox.
class GuiFileLogSink : public spdlog::sinks::base_sink<std::mutex> {
 public:
  void Configure() {
    // Directory resolution can itself log warnings through this sink. Resolve outside its lock.
    GuiFileLogStatus status;
    bool path_failed = false;
    try {
      if (auto dir = GetActiveUserConfigDir()) {
        status.path = std::filesystem::absolute(*dir / "lumice.log").u8string();
      }
    } catch (const std::exception& e) {
      status.error = e.what();
      path_failed = true;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    status_ = std::move(status);
    path_failed_ = path_failed;
  }

  bool SetEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!enabled) {
      flush_();
      file_.reset();
      status_.enabled = false;
      return false;
    }
    if (status_.enabled) {
      return true;
    }
    if (path_failed_) {
      return false;
    }
    status_.error.clear();
    try {
      if (status_.path.empty()) {
        // Atomic directory creation reserves ownership across concurrent isolated processes.
        // Retain the directory and log at exit so users can still collect diagnostics.
        const auto root = std::filesystem::temp_directory_path();
        std::random_device random;
        for (int i = 0; i < 8; ++i) {
          const auto dir = root / ("lumice-log-" + std::to_string(random()) + "-" + std::to_string(random()));
          if (std::filesystem::create_directory(dir)) {
            status_.path = std::filesystem::absolute(dir / "lumice.log").u8string();
            break;
          }
        }
        if (status_.path.empty()) {
          throw std::runtime_error("Cannot reserve an isolated temporary log directory");
        }
      }
      const auto path = std::filesystem::u8path(status_.path);
      std::filesystem::create_directories(path.parent_path());
      file_ = std::make_unique<std::ofstream>();
      errno = 0;
      file_->open(path, std::ios::out | std::ios::app | std::ios::binary);
      if (!file_->is_open()) {
        const auto error =
            errno ? std::error_code(errno, std::generic_category()) : std::make_error_code(std::errc::io_error);
        throw std::system_error(error, "Cannot open log file");
      }
      file_->exceptions(std::ios::failbit | std::ios::badbit);
      status_.enabled = true;
    } catch (const std::exception& e) {
      Fail(e.what());
    }
    return status_.enabled;
  }

  GuiFileLogStatus Status() {
    std::lock_guard<std::mutex> lock(mutex_);
    return status_;
  }

 protected:
  void sink_it_(const spdlog::details::log_msg& msg) override {
    if (file_) {
      try {
        spdlog::memory_buf_t formatted;
        formatter_->format(msg, formatted);
        file_->write(formatted.data(), static_cast<std::streamsize>(formatted.size()));
      } catch (const std::exception& e) {
        Fail(e.what());
      }
    }
  }

  void flush_() override {
    if (file_) {
      try {
        file_->flush();
      } catch (const std::exception& e) {
        Fail(e.what());
      }
    }
  }

 private:
  void Fail(const char* error) {
    status_.enabled = false;
    status_.error = error;
    file_.reset();
  }

  GuiFileLogStatus status_;
  bool path_failed_ = false;
  std::unique_ptr<std::ofstream> file_;
};

std::shared_ptr<GuiFileLogSink> g_file_sink;

}  // namespace

void InstallEarlyGuiSinks() {
  // ImGui ring buffer sink (shared between the GUI logger and the Core log callback, which
  // main() registers later next to ConstructServerForState — the callback only carries meaning once
  // a server exists to emit Core logs).
  g_imgui_log_sink = std::make_shared<ImGuiLogSink>();

  // Console sink writes to stderr, same side as logger.hpp::GetSharedSink() (the engine's own
  // console sink): the GUI process's stdout carries no log lines either, so a script piping or
  // redirecting either binary's stdout sees the same thing -- nothing diagnostic.
  auto console_sink = std::make_shared<spdlog::sinks::stderr_color_sink_mt>();
  g_file_sink = std::make_shared<GuiFileLogSink>();
  SetGuiLoggerSinks({ console_sink, g_imgui_log_sink, g_file_sink });
  GetGuiLogger().set_formatter(lumice::CreateLumiceFormatter(kGuiLogPattern));

  // Flush strategy: warning+ immediately, all levels every 1s.
  // spdlog::err = our warning level (see spdlog_levels.hpp).
  GetGuiLogger().flush_on(spdlog::level::err);
  spdlog::flush_every(std::chrono::seconds(1));
}

void ConfigureGuiFileLogging() {
  g_file_sink->Configure();
  const auto status = g_file_sink->Status();
  GUI_LOG_INFO("[GUI] File logging: disabled; destination {}",
               status.path.empty() ? "isolated temporary directory on enable" : status.path);
  if (!status.error.empty()) {
    GUI_LOG_WARNING("[GUI] File logging unavailable: {}", status.error);
  }
}

bool SetGuiFileLogging(bool enabled) {
  if (!g_file_sink) {
    return false;
  }
  const bool active = g_file_sink->SetEnabled(enabled);
  const auto status = g_file_sink->Status();
  if (!status.error.empty()) {
    GUI_LOG_WARNING("[GUI] File logging failed for '{}': {}", status.path, status.error);
  }
  return active;
}

GuiFileLogStatus GetGuiFileLogStatus() {
  return g_file_sink ? g_file_sink->Status() : GuiFileLogStatus{};
}

}  // namespace lumice::gui
