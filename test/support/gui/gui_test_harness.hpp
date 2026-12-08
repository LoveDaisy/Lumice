#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>

#include "imgui.h"
#include "imgui_internal.h"

namespace lumice::test {

class TempDir {
 public:
  TempDir() {
    static std::atomic<unsigned long long> serial{ 0 };
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    for (int attempt = 0; attempt < 100; ++attempt) {
      path_ = std::filesystem::temp_directory_path() /
              ("lumice-gui-" + std::to_string(stamp) + "-" + std::to_string(serial.fetch_add(1)));
      if (std::filesystem::create_directory(path_)) {
        return;
      }
    }
    throw std::runtime_error("Cannot create a unique GUI test directory");
  }
  ~TempDir() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }
  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;
  const std::filesystem::path& Path() const { return path_; }

 private:
  std::filesystem::path path_;
};

// For isolated ImGui-only component frames, never inside an already-running test engine frame.
// Restores the caller's context even when an assertion exits its scope.
class ScopedFrameContext {
 public:
  ScopedFrameContext() : previous_(ImGui::GetCurrentContext()), context_(ImGui::CreateContext()) {
    // CreateContext preserves an already-current context; select the new one before configuring it.
    ImGui::SetCurrentContext(context_);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1000, 800);
    io.DeltaTime = 1.0f / 60;
    io.Fonts->AddFontDefault();
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
  }
  ~ScopedFrameContext() {
    if (in_frame_) {
      ImGui::EndFrame();
    }
    ImGui::DestroyContext(context_);
    ImGui::SetCurrentContext(previous_);
  }
  ScopedFrameContext(const ScopedFrameContext&) = delete;
  ScopedFrameContext& operator=(const ScopedFrameContext&) = delete;
  template <typename Body>
  void Frame(Body&& body) {
    ImGui::SetCurrentContext(context_);
    ImGui::NewFrame();
    in_frame_ = true;
    body();
    ImGui::Render();
    in_frame_ = false;
  }

 private:
  ImGuiContext* previous_;
  ImGuiContext* context_;
  bool in_frame_ = false;
};

// Use inside the live GuiFunc; guarantees EndPopup only for a successful BeginPopupModal.
class ScopedTestModal {
 public:
  explicit ScopedTestModal(const char* name) : visible_(ImGui::BeginPopupModal(name)) {}
  ~ScopedTestModal() {
    if (visible_) {
      ImGui::EndPopup();
    }
  }
  explicit operator bool() const { return visible_; }
  ScopedTestModal(const ScopedTestModal&) = delete;
  ScopedTestModal& operator=(const ScopedTestModal&) = delete;

 private:
  bool visible_;
};

}  // namespace lumice::test
