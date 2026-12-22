#pragma once

namespace lumice {

// =================================================================================================
// The ONE default field of view for a `lens` that states neither `fov` nor `f`, shared by both
// readers of the config document.
//
// Two readers decode that object: core's `LensParam::from_json` (src/config/render_config.cpp,
// behind the CLI and the C API) and the GUI's import path (src/presenter/core_json_importer.cpp,
// `DeserializeFromJson`). Both must load the same document at the same angle, or "what the GUI
// shows" and "what the CLI renders" diverge on a key the author never wrote — a divergence no
// round-trip test on either side can see. So the number lives here, once, and both sides call
// this function rather than each carrying its own copy of it.
//
// The numbers are the ones doc/configuration.md's lens "Defaults" section has published all along:
// 90 degrees for every lens, 30 for `globe` — the outside-in perspective view of the celestial
// sphere, whose fov is capped at 90 (MaxFov) and whose sphere fills ~96% of the short edge at 30.
//
// Both readers pass whether the stable ID identifies globe.
// =================================================================================================
constexpr float LensDefaultFovDegrees(bool is_globe) {
  return is_globe ? 30.0f : 90.0f;
}

}  // namespace lumice
