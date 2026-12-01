# ==================================================================================================
# GUI target: LumiceGUI
message(STATUS "[gui] Building GUI application")

# imgui has no CMake support — manually list source files
set(IMGUI_DIR ${imgui_SOURCE_DIR})
include(${CMAKE_SOURCE_DIR}/cmake/imgui_small_button_ink.cmake)
set(IMGUI_SOURCES
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_demo.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${LUMICE_IMGUI_WIDGETS}
    ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp)

# Embed Font Awesome 6 Free Solid TTF into the GUI binary at build time.
# Uses a Python helper (scripts/embed_binary.py) instead of CMake file(READ HEX),
# which is O(n^2) on large inputs and would noticeably stretch configure time
# on the ~400KB TTF.
set(FA_TTF_SRC "${font_awesome_SOURCE_DIR}/webfonts/fa-solid-900.ttf")
set(FA_TTF_EMBED_CPP "${CMAKE_CURRENT_BINARY_DIR}/fa_solid_900_embed.cpp")
if(NOT EXISTS "${FA_TTF_SRC}")
  message(FATAL_ERROR "[gui] FontAwesome TTF not found at ${FA_TTF_SRC}. "
                      "Check the font_awesome CPM dependency in top-level CMakeLists.txt.")
endif()
find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_custom_command(
    OUTPUT "${FA_TTF_EMBED_CPP}"
    COMMAND ${Python3_EXECUTABLE}
            "${CMAKE_SOURCE_DIR}/scripts/embed_binary.py"
            "${FA_TTF_SRC}"
            "${FA_TTF_EMBED_CPP}"
            "kFaSolid900"
    DEPENDS "${FA_TTF_SRC}" "${CMAKE_SOURCE_DIR}/scripts/embed_binary.py"
    COMMENT "[gui] Embedding fa-solid-900.ttf -> fa_solid_900_embed.cpp"
    VERBATIM)

# Embed the body font (Roboto Medium) the same way. It ships inside imgui's own
# source tree (misc/fonts, Apache-2.0), so this adds no new dependency — only a
# second use of a resource CPM already fetched. Embedding rather than reading a
# file at runtime is what lets the binary render text with no font file present.
set(ROBOTO_TTF_SRC "${IMGUI_DIR}/misc/fonts/Roboto-Medium.ttf")
set(ROBOTO_TTF_EMBED_CPP "${CMAKE_CURRENT_BINARY_DIR}/roboto_medium_embed.cpp")
if(NOT EXISTS "${ROBOTO_TTF_SRC}")
  message(FATAL_ERROR "[gui] Roboto-Medium.ttf not found at ${ROBOTO_TTF_SRC}. "
                      "Check the imgui CPM dependency in top-level CMakeLists.txt.")
endif()
add_custom_command(
    OUTPUT "${ROBOTO_TTF_EMBED_CPP}"
    COMMAND ${Python3_EXECUTABLE}
            "${CMAKE_SOURCE_DIR}/scripts/embed_binary.py"
            "${ROBOTO_TTF_SRC}"
            "${ROBOTO_TTF_EMBED_CPP}"
            "kRobotoMedium"
    DEPENDS "${ROBOTO_TTF_SRC}" "${CMAKE_SOURCE_DIR}/scripts/embed_binary.py"
    COMMENT "[gui] Embedding Roboto-Medium.ttf -> roboto_medium_embed.cpp"
    VERBATIM)

# OBJECT library: shared between LumiceGUI and gui_test
add_library(lumice_gui_obj OBJECT
    ${PROJ_SRC_DIR}/gui/app.cpp
    ${PROJ_SRC_DIR}/gui/analyze_runtime.cpp
    ${PROJ_SRC_DIR}/gui/views/path_inspector.cpp
    ${PROJ_SRC_DIR}/gui/views/inspector_sky.cpp
    ${PROJ_SRC_DIR}/gui/views/inspector_crystal.cpp
    ${PROJ_SRC_DIR}/gui/views/inspector_profile.cpp
    ${PROJ_SRC_DIR}/gui/views/inspector_readouts.cpp
    ${PROJ_SRC_DIR}/presenter/analyze_viewmodel.cpp
    ${PROJ_SRC_DIR}/presenter/analyze_session.cpp
    ${PROJ_SRC_DIR}/presenter/inspector_data.cpp
    ${PROJ_SRC_DIR}/gui/analyze_workspace.cpp
    ${PROJ_SRC_DIR}/gui/analyze_map_view.cpp
    ${PROJ_SRC_DIR}/gui/analyze_map_renderer.cpp
    ${PROJ_SRC_DIR}/gui/analyze_overview.cpp
    ${PROJ_SRC_DIR}/gui/analyze_point_view.cpp
    ${PROJ_SRC_DIR}/gui/analyze_survey.cpp
    ${PROJ_SRC_DIR}/gui/annotation_anchors.cpp
    ${PROJ_SRC_DIR}/gui/analysis_panel.cpp
    ${PROJ_SRC_DIR}/gui/angular_dist_picker.cpp
    ${PROJ_SRC_DIR}/gui/app_panels.cpp
    ${PROJ_SRC_DIR}/gui/color_window.cpp
    ${PROJ_SRC_DIR}/gui/components/controls.cpp
    ${PROJ_SRC_DIR}/gui/config_summary.cpp
    ${PROJ_SRC_DIR}/gui/config_summary_window.cpp
    ${PROJ_SRC_DIR}/gui/crystal_preview.cpp
    ${PROJ_SRC_DIR}/gui/defaults_diff.cpp
    ${PROJ_SRC_DIR}/gui/defaults_panel.cpp
    ${PROJ_SRC_DIR}/gui/destructive_style.cpp
    ${PROJ_SRC_DIR}/gui/diagnostics_platform.cpp
    ${PROJ_SRC_DIR}/gui/diagnostics_report.cpp
    ${PROJ_SRC_DIR}/gui/face_number_overlay.cpp
    ${PROJ_SRC_DIR}/gui/export_fbo_renderer.cpp
    ${PROJ_SRC_DIR}/gui/edit_modals.cpp
    ${PROJ_SRC_DIR}/gui/field_editor_registry.cpp
    ${PROJ_SRC_DIR}/gui/panels.cpp
    ${PROJ_SRC_DIR}/gui/file_io.cpp
    ${PROJ_SRC_DIR}/gui/preview_renderer.cpp
    ${PROJ_SRC_DIR}/gui/screenshot_export_options.cpp
    ${PROJ_SRC_DIR}/gui/semantic_colors.cpp
    ${PROJ_SRC_DIR}/gui/crystal_renderer.cpp
    ${PROJ_SRC_DIR}/gui/thumbnail_cache.cpp
    ${PROJ_SRC_DIR}/gui/gl_init.cpp
    ${PROJ_SRC_DIR}/gui/gui_logger.cpp
    ${PROJ_SRC_DIR}/gui/gui_state_reconcile.cpp
    ${PROJ_SRC_DIR}/gui/overlay_labels.cpp
    ${PROJ_SRC_DIR}/gui/server_poller.cpp
    ${PROJ_SRC_DIR}/gui/stb_impl.cpp
    ${PROJ_SRC_DIR}/gui/symmetry_ui.cpp
    ${PROJ_SRC_DIR}/gui/table_focus_ring.cpp
    ${PROJ_SRC_DIR}/gui/theme.cpp
    ${PROJ_SRC_DIR}/gui/tooltip.cpp
    ${PROJ_SRC_DIR}/gui/ui_scale.cpp
    ${PROJ_SRC_DIR}/gui/user_defaults.cpp
    ${PROJ_SRC_DIR}/gui/view_look_at.cpp
    ${PROJ_SRC_DIR}/gui/window_sizing.cpp
    ${FA_TTF_EMBED_CPP}
    ${ROBOTO_TTF_EMBED_CPP}
    ${IMGUI_SOURCES})

target_include_directories(lumice_gui_obj PUBLIC
    ${PROJ_SRC_DIR}
    ${PROJ_SRC_DIR}/include        # public C API header, was reached via `lumice`
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
    ${stb_SOURCE_DIR}
    ${IconFontCppHeaders_SOURCE_DIR})

# lumice_gui_obj deliberately does NOT declare a dependency on `lumice`, so that each
# final target picks the core flavor it needs: LumiceGUI links the `lumice` library
# (the product boundary — GUI reaches core only through the C API), while gui_test links
# `lumice_obj` directly (white-box tests reference internal symbols, which a shared
# `lumice` does not export). CMake OBJECT libraries do not forward another OBJECT
# library's `.o` files, so this split cannot be expressed on lumice_gui_obj itself;
# `PRIVATE` would not help either — it still propagates as `$<LINK_ONLY:...>`.
if(WIN32)
  target_link_libraries(lumice_gui_obj PUBLIC
      glfw
      nfd
      glad_gl
      winmm)
  # ImGui auto-detects GLAD2 via __has_include(<glad/gl.h>) — no loader definition needed.
else()
  target_link_libraries(lumice_gui_obj PUBLIC
      glfw
      nfd
      OpenGL::GL)
endif()

# The GUI uses these header-only libs directly (gui_logger.hpp, file_io). They used to
# arrive incidentally through `lumice_obj PUBLIC ... -> lumice -> lumice_gui_obj`;
# declare them here now that the dependency on `lumice` is gone.
target_link_libraries(lumice_gui_obj PUBLIC
    nlohmann_json::nlohmann_json
    spdlog::spdlog_header_only
    tl::expected)

# GLFW_INCLUDE_NONE: prevent GLFW from including GL headers — gl_common.h provides them
# per platform (macOS: gl3.h, Linux: GL/gl.h+glext.h, Windows: glad/gl.h)
target_compile_definitions(lumice_gui_obj PUBLIC GLFW_INCLUDE_NONE)

target_compile_definitions(lumice_gui_obj PUBLIC IMGUI_ENABLE_TEST_ENGINE)
target_compile_definitions(lumice_gui_obj PRIVATE SPDLOG_ACTIVE_LEVEL=SPDLOG_LEVEL_DEBUG)

if(APPLE)
  target_compile_definitions(lumice_gui_obj PRIVATE GL_SILENCE_DEPRECATION)
endif()

if(NOT MSVC)
  target_compile_options(lumice_gui_obj PRIVATE -Wall -Wextra)
endif()

# Main executable (links stubs for test engine hooks — no-ops in production)
# util/env_knobs.cpp is compiled into the shell binary itself: GUI TUs consume
# env::AnalyzeDebugDetails() directly (env-var-policy.md — pure display knob, re-read
# per call, never cached), and src/util/ is outside the gui C-API prohibition. But the
# registry is a *compiled* foundation TU: in the shared flavor LumiceGUI links only
# liblumice.so, whose Release build hides every internal symbol (-fvisibility=hidden,
# export surface = the capability-header whitelist), so the shell cannot take the
# symbol from the library the way the static archive allowed. Compiling the registry
# into the executable keeps the single source implementation; the library's own copy
# stays hidden for engine-internal callers, and in the static flavor the archive
# member is never pulled because the explicit object already defines the symbols.
add_executable(LumiceGUI
    ${PROJ_SRC_DIR}/gui/main.cpp
    ${PROJ_SRC_DIR}/gui/imgui_te_stubs.cpp
    ${PROJ_SRC_DIR}/util/env_knobs.cpp)
# `lumice` (shared: the dylib; static: the archive) — the product keeps reaching core
# through the C API only.
target_link_libraries(LumiceGUI PRIVATE lumice_gui_obj lumice)
# Windows shared builds: the same delay-load wiring as the CLI (defined in src/CMakeLists.txt,
# which is processed before this directory). The loader TU is C with no engine dependency, so
# the GUI's C-API-only boundary is intact: it is the code that BRINGS the C API's provider in.
if(WIN32 AND BUILD_SHARED_LIBS)
  lumice_wire_engine_delay_load(LumiceGUI)
endif()

# Windows: embed icon via .rc resource.
# Console subsystem (no WIN32_EXECUTABLE) is used intentionally — GUI subsystem
# assigns shorter thread time slices, dropping compute throughput by ~3.4x.
# The console window is released via FreeConsole() at startup in main.cpp.
if(WIN32)
  set(LUMICE_ICO_PATH "${CMAKE_SOURCE_DIR}/resources/lumice.ico")
  # Check both existence and minimum size (LFS pointer stubs are ~130 bytes)
  if(EXISTS "${LUMICE_ICO_PATH}")
    file(SIZE "${LUMICE_ICO_PATH}" _ico_size)
  endif()
  if(EXISTS "${LUMICE_ICO_PATH}" AND _ico_size GREATER 1000)
    configure_file(
        "${PROJ_SRC_DIR}/gui/lumice.rc.in"
        "${CMAKE_CURRENT_BINARY_DIR}/lumice.rc"
        @ONLY)
    target_sources(LumiceGUI PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/lumice.rc")
  else()
    message(STATUS "[gui] Icon resource skipped (LFS file not fetched)")
  endif()
endif()

# macOS: .app bundle with icon and Info.plist
if(APPLE)
  set(LUMICE_ICNS "${CMAKE_SOURCE_DIR}/resources/lumice.icns")
  set_source_files_properties(${LUMICE_ICNS} PROPERTIES
      MACOSX_PACKAGE_LOCATION Resources)
  target_sources(LumiceGUI PRIVATE ${LUMICE_ICNS})

  set_target_properties(LumiceGUI PROPERTIES
      MACOSX_BUNDLE TRUE
      MACOSX_BUNDLE_INFO_PLIST "${PROJ_SRC_DIR}/gui/Info.plist.in"
      MACOSX_BUNDLE_ICON_FILE "lumice.icns")

  target_link_libraries(LumiceGUI PRIVATE
      "-framework Cocoa"
      "-framework IOKit"
      "-framework CoreVideo")
endif()

# Linux/macOS shared builds: the same rpath wiring as the CLI (defined in src/CMakeLists.txt,
# which is processed before this directory). It sits after the bundle block above on purpose:
# on macOS the function reads MACOSX_BUNDLE to know how far lib/ is from the executable. On
# Linux x86_64 that rpath is also what lets the loader pick the ISA-tiered engine; the
# comment on the function has the whole story.
if(BUILD_SHARED_LIBS AND NOT WIN32)
  lumice_wire_engine_rpath(LumiceGUI)
endif()

if(APPLE)
  install(TARGETS LumiceGUI BUNDLE DESTINATION .)
else()
  install(TARGETS LumiceGUI DESTINATION "${CMAKE_INSTALL_PREFIX}")
endif()
