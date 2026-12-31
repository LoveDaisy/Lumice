#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <thread>

#include "gui/analyze_runtime.hpp"

namespace lumice::test {

// C16's regular-prism 3-5 / Parry scene. The Random variant is C01's
// literal-path geometry; no legacy diagnostics or label-class assertion is copied.
inline presenter::InspectorInput InspectorPrism(bool random = false) {
  presenter::InspectorInput input;
  input.shape.height = 1;
  std::fill_n(input.shape.face_distance, 6, 1.0);
  input.faces = { 3, 5 };
  input.sun = { std::cos(20.0 * 3.14159265358979323846 / 180), 0, std::sin(20.0 * 3.14159265358979323846 / 180) };
  input.law.azimuth = { 1, 0, 360 };
  input.law.latitude = random ? LUMICE_AnalyzeDistribution{ 1, 0, 180 } : LUMICE_AnalyzeDistribution{ 0, 0, 0 };
  input.law.roll = random ? LUMICE_AnalyzeDistribution{ 1, 0, 360 } : LUMICE_AnalyzeDistribution{ 0, 0, 0 };
  input.wavelength_indices = { 1.307, 1.317 };
  input.ensemble.height.center = 1;
  for (auto& face : input.ensemble.face_distance) {
    face.center = 1;
  }
  input.ensemble.azimuth = { 1, 0, 360 };
  input.ensemble.zenith = random ? LUMICE_Distribution{ 1, 90, 180 } : LUMICE_Distribution{ 0, 90, 0 };
  input.ensemble.roll = random ? LUMICE_Distribution{ 1, 0, 360 } : LUMICE_Distribution{ 0, 0, 0 };
  return input;
}

inline presenter::FrozenLampScene InspectorLampScene(double distance = 20) {
  std::string json = R"({"crystal":[{"id":7,"type":"prism","shape":{"height":1},
    "axis":{"zenith":90,"roll":0,"azimuth":{"type":"uniform","mean":0,"std":360}}}],
    "filter":[],"render":[],"scene":{"ray_num":2048,"max_hits":8,
    "light_source":{"type":"lamp","altitude":20,"azimuth":0,"distance":20,"radius":0.15,"range":0,"extinction":0,
    "spectrum":[{"wavelength":550.2,"weight":1}]},
    "scattering":[{"prob":0,"entries":[{"crystal":7,"proportion":1}]}]}})";
  LUMICE_Scene* raw = nullptr;
  presenter::FrozenLampScene frozen;
  const std::string distance_field = "\"distance\":20";
  json.replace(json.find(distance_field), distance_field.size(), "\"distance\":" + std::to_string(distance));
  if (LUMICE_SceneFromJson(json.c_str(), &raw) == LUMICE_OK) {
    frozen.scene = { raw, [](const LUMICE_Scene* p) { LUMICE_SceneDestroy(const_cast<LUMICE_Scene*>(p)); } };
  }
  frozen.capture_id = 71;
  frozen.discovery_generation = 19;
  frozen.crystal_id = 7;
  frozen.physical_symmetry = 7;
  return frozen;
}

inline gui::InspectorEdit InspectorCommand(gui::InspectorEdit::Kind kind, int index = 0, int node = 0) {
  gui::InspectorEdit edit;
  edit.kind = kind;
  edit.index = index;
  edit.node = node;
  return edit;
}

// This is a hang backstop, not a performance assertion or a completion clock.
// The sole success predicate is that the real owned future has drained.
inline bool DrainInspector(gui::AnalyzeRuntime& runtime) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
  while (runtime.Busy() && std::chrono::steady_clock::now() < deadline) {
    runtime.Poll();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return !runtime.Busy();
}

}  // namespace lumice::test
