#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>

#include "gui/app.hpp"
#include "gui/gui_logger.hpp"
#include "gui/log_sink.hpp"
#include "support/user_defaults_test_env.hpp"

namespace lumice::gui {
namespace {

std::string ReadLog(const std::filesystem::path& path) {
  std::ifstream in(path);
  return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
}

class FileLoggingChain : public ::testing::Test {
 protected:
  void SetUp() override {
    root_ = lumice::test_user_defaults::FreshOverlayDir("file_logging_chain");
    // Isolate every OS directory anchor before asking the real directory resolver anything.
    const auto home = (root_ / "home").string();
    lumice::test::SetEnvVar("HOME", home.c_str());
    lumice::test::SetEnvVar("APPDATA", home.c_str());
    lumice::test::SetEnvVar("XDG_CONFIG_HOME", home.c_str());
    personal_ = *GetUserConfigDir();
    std::ofstream(personal_ / "lumice.log") << "personal sentinel\n";
    saved_sinks_ = GetGuiLogger().sinks();
    saved_level_ = GetGuiLogger().level();
    saved_ring_ = g_imgui_log_sink;
    InstallEarlyGuiSinks();
    ring_ = g_imgui_log_sink;
    SetGuiLogLevel(spdlog::level::trace);
  }

  void TearDown() override {
    SetGuiFileLogging(false);
    SetUserConfigSourceForProcess(kTestHarnessUserConfigDefault);
    ConfigureGuiFileLogging();
    spdlog::flush_every(std::chrono::seconds(0));
    SetGuiLoggerSinks(std::move(saved_sinks_));
    g_imgui_log_sink = saved_ring_;
    SetGuiLogLevel(saved_level_);
    if (!isolated_.empty()) {
      std::filesystem::remove_all(isolated_);
    }
    std::filesystem::remove_all(root_);
  }

  void Attach(UserConfigSource source, const std::filesystem::path& dir = {}) {
    SetUserConfigSourceForProcess(source, dir);
    ConfigureGuiFileLogging();
  }

  lumice::test_user_defaults::ScopedNoUserConfigDirEnv env_;
  std::filesystem::path root_, personal_, isolated_;
  std::shared_ptr<ImGuiLogSink> ring_, saved_ring_;
  std::vector<spdlog::sink_ptr> saved_sinks_;
  spdlog::level::level_enum saved_level_;
};

TEST_F(FileLoggingChain, NormalModeOnlyAppendsWhenEnabledAndReopeningPreservesRecords) {
  Attach(UserConfigSource::kAutoDetect);
  const auto file = personal_ / "lumice.log";
  EXPECT_FALSE(GetGuiFileLogStatus().enabled);
  GUI_LOG_WARNING("while disabled");
  GetGuiLogger().flush();
  EXPECT_EQ(ReadLog(file), "personal sentinel\n");
  ASSERT_TRUE(SetGuiFileLogging(true));
  EXPECT_EQ(std::filesystem::u8path(GetGuiFileLogStatus().path), std::filesystem::absolute(file));
  GUI_LOG_WARNING("first enabled record");
  SetGuiFileLogging(false);
  const auto first = ReadLog(file);
  EXPECT_NE(first.find("personal sentinel"), std::string::npos);
  EXPECT_NE(first.find("first enabled record"), std::string::npos);
  GUI_LOG_WARNING("disabled interval");
  GetGuiLogger().flush();
  EXPECT_EQ(ReadLog(file), first);
  ASSERT_TRUE(SetGuiFileLogging(true));
  GUI_LOG_WARNING("second enabled record");
  SetGuiFileLogging(false);
  EXPECT_EQ(ReadLog(file).substr(0, first.size()), first);
  EXPECT_NE(ReadLog(file).find("second enabled record"), std::string::npos);
  EXPECT_EQ(ReadLog(file).find("disabled interval"), std::string::npos);
}

TEST_F(FileLoggingChain, ExplicitModeCreatesNothingUntilEnabledAndNeverWritesPersonalLogs) {
  const auto dir = root_ / "profile";
  Attach(UserConfigSource::kExplicitDir, dir);
  GUI_LOG_WARNING("disabled profile");
  GetGuiLogger().flush();
  EXPECT_FALSE(std::filesystem::exists(dir));
  ASSERT_TRUE(SetGuiFileLogging(true));
  GUI_LOG_WARNING("profile record");
  SetGuiFileLogging(false);
  EXPECT_EQ(std::filesystem::u8path(GetGuiFileLogStatus().path), std::filesystem::absolute(dir / "lumice.log"));
  EXPECT_NE(ReadLog(dir / "lumice.log").find("profile record"), std::string::npos);
  EXPECT_EQ(ReadLog(personal_ / "lumice.log"), "personal sentinel\n");
}

TEST_F(FileLoggingChain, DisabledConfigUsesAnExclusiveRetainedTemporaryLog) {
  Attach(UserConfigSource::kDisabled);
  EXPECT_TRUE(GetGuiFileLogStatus().path.empty());
  ASSERT_TRUE(SetGuiFileLogging(true));
  const auto path = std::filesystem::u8path(GetGuiFileLogStatus().path);
  isolated_ = path.parent_path();
  EXPECT_NE(isolated_, personal_);
  EXPECT_TRUE(std::filesystem::equivalent(isolated_.parent_path(), std::filesystem::temp_directory_path()));
  GUI_LOG_WARNING("isolated record");
  SetGuiFileLogging(false);
  EXPECT_NE(ReadLog(path).find("isolated record"), std::string::npos);
  ASSERT_TRUE(SetGuiFileLogging(true));
  EXPECT_EQ(GetGuiFileLogStatus().path, path.u8string());
  SetGuiFileLogging(false);
  spdlog::flush_every(std::chrono::seconds(0));
  InstallEarlyGuiSinks();
  Attach(UserConfigSource::kDisabled);
  ASSERT_TRUE(SetGuiFileLogging(true));
  const auto second_path = std::filesystem::u8path(GetGuiFileLogStatus().path);
  EXPECT_NE(second_path, path);
  SetGuiFileLogging(false);
  std::filesystem::remove_all(second_path.parent_path());
  EXPECT_EQ(ReadLog(personal_ / "lumice.log"), "personal sentinel\n");
}

TEST_F(FileLoggingChain, AnUnavailableExplicitPathFailsOffWithNonFileDiagnosticsAndCanBeRetried) {
  const auto dir = root_ / "blocked";
  std::ofstream(dir) << "directory blocker";
  Attach(UserConfigSource::kExplicitDir, dir);
  EXPECT_FALSE(SetGuiFileLogging(true));
  EXPECT_FALSE(GetGuiFileLogStatus().enabled);
  EXPECT_FALSE(GetGuiFileLogStatus().error.empty());
  EXPECT_EQ(std::filesystem::u8path(GetGuiFileLogStatus().path), std::filesystem::absolute(dir / "lumice.log"));
  bool diagnostic = false;
  ring_->ForEachEntry(
      [&](size_t, const LogEntry& e) { diagnostic |= e.message.find("File logging failed") != std::string::npos; });
  EXPECT_TRUE(diagnostic);
  const auto before = ring_->Size();
  GUI_LOG_WARNING("still diagnosable");
  EXPECT_GT(ring_->Size(), before);
  EXPECT_EQ(ReadLog(personal_ / "lumice.log"), "personal sentinel\n");
  EXPECT_EQ(ReadLog(dir), "directory blocker");
  std::filesystem::remove(dir);
  ASSERT_TRUE(SetGuiFileLogging(true));
  GUI_LOG_WARNING("retry record");
  SetGuiFileLogging(false);
  EXPECT_NE(ReadLog(dir / "lumice.log").find("retry record"), std::string::npos);
}

TEST_F(FileLoggingChain, AnUnavailableDefaultDirectoryRetainsIsolatedLoggingAndDiagnostics) {
  lumice::test::UnsetEnvVar("HOME");
  lumice::test::UnsetEnvVar("APPDATA");
  lumice::test::UnsetEnvVar("XDG_CONFIG_HOME");
  Attach(UserConfigSource::kAutoDetect);
  EXPECT_GT(ring_->Size(), 0u);
  ASSERT_TRUE(SetGuiFileLogging(true));
  const auto path = std::filesystem::u8path(GetGuiFileLogStatus().path);
  isolated_ = path.parent_path();
  EXPECT_NE(isolated_, personal_);
  GUI_LOG_WARNING("no config directory record");
  SetGuiFileLogging(false);
  EXPECT_NE(ReadLog(path).find("no config directory record"), std::string::npos);
  EXPECT_EQ(ReadLog(personal_ / "lumice.log"), "personal sentinel\n");
}

TEST_F(FileLoggingChain, ADirectoryAtTheLogPathIsReportedWithoutTouchingPersonalLogs) {
  const auto dir = root_ / "profile";
  std::filesystem::create_directories(dir / "lumice.log");
  Attach(UserConfigSource::kExplicitDir, dir);
  EXPECT_FALSE(SetGuiFileLogging(true));
  EXPECT_FALSE(GetGuiFileLogStatus().error.empty());
  EXPECT_EQ(ReadLog(personal_ / "lumice.log"), "personal sentinel\n");
}

}  // namespace
}  // namespace lumice::gui
