#include "presenter/field_schema.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <limits>
#include <unordered_map>

#include "include/lumice_render.h"
#include "presenter/ray_num_domain.hpp"
#include "util/fatal.hpp"
#include "util/slider_format_rules.hpp"
namespace lumice::gui {
namespace {
struct Applicability {
  bool enabled = true;
  const char* disabled_reason = nullptr;
  const char* note = nullptr;
};
using ApplicabilityFn = std::function<Applicability(const SceneDocument&, bool)>;
using FloatDomainFn = std::function<std::pair<float, float>(const SceneDocument&)>;
template <typename T>
using SlotFn = std::function<T*(SceneDocument&)>;
Applicability AlwaysApplies(const SceneDocument&, bool) {
  return {};
}
FloatDomainFn FixedDomain(float low, float high) {
  return [=](const SceneDocument&) { return std::pair<float, float>{ low, high }; };
}
FieldSchemaEntry Labelled(FieldSchemaEntry e, const char* label) {
  e.label = label;
  return e;
}
FieldSchemaEntry SettingsPopupOnly(FieldSchemaEntry e) {
  e.has_main_panel_surface = false;
  return e;
}
FieldSchemaEntry Base(FieldEditorKind kind, ApplicabilityFn applicable) {
  FieldSchemaEntry e;
  e.kind = kind;
  e.Constraint = [=](const SceneDocument& s, bool bg) {
    const auto a = applicable(s, bg);
    FieldEditorConstraint c;
    c.enabled = a.enabled;
    c.disabled_reason = a.disabled_reason;
    c.inactive_note = a.note;
    return c;
  };
  return e;
}
FieldSchemaEntry FloatField(SlotFn<float> slot, FloatDomainFn domain, const char* fmt,
                            SliderScale scale = SliderScale::kLinear, ApplicabilityFn applicable = AlwaysApplies) {
  auto e = Base(FieldEditorKind::kFloatSlider, applicable);
  e.float_slot = slot;
  const auto base = e.Constraint;
  e.Constraint = [=](const SceneDocument& s, bool bg) {
    auto c = base(s, bg);
    const auto bounds = domain(s);
    c.has_numeric_domain = true;
    c.min_value = bounds.first;
    c.max_value = bounds.second;
    c.fmt = fmt;
    c.scale = scale;
    return c;
  };
  return e;
}
FieldSchemaEntry IntField(SlotFn<int> slot, int low, int high, ApplicabilityFn applicable = AlwaysApplies) {
  auto e = Base(FieldEditorKind::kIntSlider, applicable);
  e.int_slot = slot;
  const auto base = e.Constraint;
  e.Constraint = [=](const SceneDocument& s, bool bg) {
    auto c = base(s, bg);
    c.has_numeric_domain = true;
    c.min_value = low;
    c.max_value = high;
    return c;
  };
  return e;
}
FieldSchemaEntry BoolField(SlotFn<bool> slot, ApplicabilityFn applicable = AlwaysApplies,
                           std::function<bool(const SceneDocument&, bool)> effective = nullptr) {
  auto e = Base(FieldEditorKind::kCheckbox, applicable);
  e.bool_slot = slot;
  e.effective_bool = effective;
  return e;
}
FieldSchemaEntry ColorField(SlotFn<float> slot, ApplicabilityFn applicable = AlwaysApplies) {
  auto e = Base(FieldEditorKind::kColor, applicable);
  e.color_slot = slot;
  return e;
}
FieldSchemaEntry ComboField(SlotFn<int> slot, const char* const* names, int count,
                            ApplicabilityFn applicable = AlwaysApplies) {
  auto e = Base(FieldEditorKind::kCombo, applicable);
  e.int_slot = slot;
  e.choices = names;
  e.choice_count = count;
  return e;
}
FieldSchemaEntry UnlocksLookAtOnEdit(FieldSchemaEntry e) {
  e.unlock_look_at = true;
  return e;
}
FieldSchemaEntry Special(FieldControl control, FieldEditorKind kind = FieldEditorKind::kCombo) {
  auto e = Base(kind, AlwaysApplies);
  e.control = control;
  return e;
}
FieldSchemaEntry LensTypeField() {
  return Special(FieldControl::kLens);
}
FieldSchemaEntry RayAllocationField() {
  return Special(FieldControl::kAllocation);
}
FieldSchemaEntry AspectPresetField() {
  return Special(FieldControl::kAspect);
}
FieldSchemaEntry CustomSpectrumField() {
  return Special(FieldControl::kCustomSpectrum, FieldEditorKind::kListEditor);
}
FieldSchemaEntry SpectrumField(bool lamp = false) {
  auto e = ComboField([=](SceneDocument& s) { return lamp ? &s.lamp.spectrum_index : &s.sun.spectrum_index; },
                      kSpectrumNames, kSpectrumCount);
  e.control = FieldControl::kSpectrum;
  return e;
}
FieldSchemaEntry BackgroundPathField() {
  return Special(FieldControl::kBackground, FieldEditorKind::kListEditor);
}
FieldSchemaEntry SimResolutionField() {
  return ComboField([](SceneDocument& s) { return &s.renderer.sim_resolution_index; }, kSimResolutionLabels,
                    kSimResolutionCount);
}
Applicability NotUnderFullSky(const SceneDocument& state, bool background_loaded) {
  if (LensIsFullSky(state.renderer.lens_type)) {
    return { false, "A full-sky lens shows every direction at once, so this view angle does not apply." };
  }
  return {};
}

Applicability NotUnderFullSkyOrGlobe(const SceneDocument& state, bool background_loaded) {
  const Applicability full_sky = NotUnderFullSky(state, background_loaded);
  if (!full_sky.enabled) {
    return full_sky;
  }
  if (state.renderer.lens_type == kLensTypeGlobe) {
    return { false, "The Globe lens orbits the observer around the sphere; roll is locked to 0." };
  }
  return {};
}

// renderer.front's gate: the same lens set as NotUnderFullSkyOrGlobe (reused, not restated), with a
// reason of its own — that gate's Globe wording is about roll, and the thing worth telling the user
// here is that the choice is only set aside, not lost (EffectiveFrontForLens, gui_state.hpp).
Applicability WhenFrontClipApplies(const SceneDocument& state, bool background_loaded) {
  if (!NotUnderFullSkyOrGlobe(state, background_loaded).enabled) {
    return { false,
             "This lens has no front or back to clip, so the front-hemisphere clip does not apply. "
             "Your previous choice is kept and comes back when you switch to a lens that uses it." };
  }
  return {};
}

Applicability GlobeBackFadeNote(const SceneDocument& state, bool background_loaded) {
  if (state.renderer.lens_type != kLensTypeGlobe) {
    return { true, nullptr,
             "Only the Globe lens has a far side to show, so this value is not used right now. "
             "It is kept and applies when you switch to Globe." };
  }
  return {};
}

// doc/rendering/print-mode-subtractive-ink.md §7 instance 1. Ordered BEFORE the "is an image loaded" check on
// purpose: when both reasons hold, print is the one the user has to act on — loading an image would
// not enable the control, and a reason that stops being true when you satisfy it is the wrong
// reason to show.
//
// The exclusion is physical, not merely a greyed control: a background photograph is a picture of
// the sky the halo is drawn ON TOP of, which only means anything under an operator that ADDS light.
// Print multiplies the paper down by a transmittance, so compositing the two would darken the
// photograph everywhere the halo is bright — the wrong direction, not merely an odd look. The other
// half of this instance is app_panels.cpp's `pp.bg.enabled`, which is what actually keeps the
// texture out of the frame.
Applicability WhenBackgroundLoaded(const SceneDocument& state, bool background_loaded) {
  if (IsPrintTone(state.renderer)) {
    return { false,
             "A background photo is additive — the halo is drawn on top of the sky in it. Print lays "
             "subtractive ink on paper, which can only darken it. Disabled while Mode is Print." };
  }
  // The channel-B-R display mode takes the colour channel over the same way print does (the same
  // rule, applied to a diagnostic rather than an operator): a photo composited over the grey B - R
  // image would put the photo's own colours into the reading. Second in line after print for the
  // reason above — while print is on, this mode is inert and so is its exclusion.
  if (IsChannelBrDisplay(state.renderer)) {
    return { false,
             "The Channel B-R display shows blue minus red of the halo itself; a photo underneath "
             "would mix its own colours into the reading. Disabled while the preview shows Channel B-R." };
  }
  if (!background_loaded) {
    return { false, "No background image is loaded." };
  }
  return {};
}

Applicability WhenBackgroundShown(const SceneDocument& state, bool background_loaded) {
  const Applicability loaded = WhenBackgroundLoaded(state, background_loaded);
  if (!loaded.enabled) {
    return loaded;
  }
  if (!state.bg_show) {
    return { false, "The background image is hidden." };
  }
  return {};
}

// doc/rendering/print-mode-subtractive-ink.md §7 instance 4. Named in the same verb form as NotUnderFullSky
// above, and gating the same kind of thing: a field that still HAS a value and still round-trips,
// but that the current configuration gives no way to observe.
//
// Unlike instance 1 (the background photo) there is nothing to switch off here — the CLI's print
// operator already draws every overlay line by density and never reads these colours
// (test_render_consumer_print_mode.cpp's AnnotationColourDoesNotReachThePaper is that claim), and
// the preview shader's own overlay branch does the same. So this gate is purely the user-visible
// half: without it the swatch invites an edit that changes nothing on screen, which is precisely
// the "quietly not the picture you asked for" failure the notices elsewhere exist to prevent.
Applicability NotUnderPrintMode(const SceneDocument& state, bool background_loaded) {
  if (IsPrintTone(state.renderer)) {
    return { false,
             "Print mode draws overlay lines by ink density, not by hue, so this colour has no "
             "effect. It is kept and applies again when Tone is Screen." };
  }
  return {};
}

// The two GROUND colours, one per operator (doc/rendering/print-mode-subtractive-ink.md: `background` is the
// sky light is added to, `paper` is the sheet ink is laid on). Both are stored settings either
// way; which one the Display panel SHOWS in its single swatch row is that panel's own view rule,
// now decided by the tone locally instead of by these gates (the gates no longer disable).
Applicability GroundColourNote(const SceneDocument& state, bool background_loaded) {
  if (IsPrintTone(state.renderer)) {
    return { true, nullptr,
             "Print mode lays ink on paper, so the sky colour is not used on the frame right "
             "now. It is kept and applies again when Mode is Screen." };
  }
  return {};
}

Applicability PaperColourNote(const SceneDocument& state, bool background_loaded) {
  if (!IsPrintTone(state.renderer)) {
    return { true, nullptr,
             "Screen mode adds light to the sky colour, so the paper colour is not used on the "
             "frame right now. It applies when Mode is Print." };
  }
  return {};
}

// The display-mode combo's gate. The field is kept and round-trips under print, but print never
// computes R and B separately, so there is no B - R to show — the same "kept, applies again" shape
// as the gates above.
Applicability DisplayModeUnderScreenTone(const SceneDocument& state, bool background_loaded) {
  if (IsPrintTone(state.renderer)) {
    return { false,
             "Print lays one neutral ink and has no separate red and blue to subtract, so the display "
             "mode has no effect. It is kept and applies again when Mode is Screen." };
  }
  return {};
}

const std::unordered_map<std::string, FieldSchemaEntry>& Registry() {
  static const std::unordered_map<std::string, FieldSchemaEntry> kRegistry = [] {
    std::unordered_map<std::string, FieldSchemaEntry> map;

    // ---- sun ----
    // Labels are the words the Sun / Simulation / View / Display panels print beside each control
    // — panels.cpp and app_panels.cpp build their widget ids from these through PanelLabel(), and
    // the Summary page prints them through LabelFor(), so the two cannot spell one field two ways.
    map.emplace("sun.altitude", Labelled(FloatField([](SceneDocument& s) { return &s.sun.altitude; },
                                                    FixedDomain(-90.0f, 90.0f), "%.1f"),
                                         "Altitude"));
    // The one row in this registry the pairing gate covers, and it is here on evidence rather than
    // on principle: swept at the measured 179 px slider width, this domain under "%.1f" froze for 4
    // pixels of drag -- the same order as the axis spread sliders, and nobody had noticed. Band and
    // format are named once and handed to both the gate and the field, so the assertion cannot
    // drift away from what renders.
    //
    // "%.2f" and not the "%.3g" its axis siblings took: this slider is kLinear, so it quantizes by
    // a constant AMOUNT per pixel and an absolute format is the family that matches it -- putting a
    // relative format on it would be the same mismatch as the defect, in the other direction. The
    // rest of this registry is out of the gate's reach for a structural reason, not an oversight:
    // most of its domains are FloatDomainFn closures over live SceneDocument (renderer.fov and friends),
    // so their bounds are not constant expressions and no static_assert can read them. The other
    // constant-domain row, sim.ray_num_millions below, is gated too — in presenter/ray_num_domain.hpp,
    // where its quadruple is defined once for this row and the analysis panel's.
    {
      // 0 is legal here and means a point source: the engine's default scene ships diameter 0.0
      // and the CLI/JSON path has never had a lower bound. The old 0.1 was carried over verbatim
      // from the first panel commit with no recorded reason -- do not copy it back.
      constexpr float kSunDiameterMin = 0.0f;
      constexpr float kSunDiameterMax = 5.0f;
      constexpr const char* kSunDiameterFmt = "%.2f";
      static_assert(
          slider_format::FormatIsFineEnough(kSunDiameterFmt, SliderScale::kLinear, kSunDiameterMin, kSunDiameterMax),
          "the sun diameter slider's format is coarser than its linear mapping resolves");
      map.emplace("sun.diameter", Labelled(FloatField([](SceneDocument& s) { return &s.sun.diameter; },
                                                      FixedDomain(kSunDiameterMin, kSunDiameterMax), kSunDiameterFmt),
                                           "Diameter"));
    }
    map.emplace("sun.spectrum", Labelled(SpectrumField(), "Spectrum"));
    // The OPTIONAL companion row, present only while a custom spectrum is in use — its value is
    // the wavelength/weight array, edited through the SAME entry the spectrum row opens (one
    // editor, no side door), so the generated row is not left read-only beside an editable
    // sibling.
    map.emplace("sun.custom_spectrum", CustomSpectrumField());
    map.emplace("use_lamp", BoolField([](SceneDocument& s) { return &s.use_lamp; }));
    const auto lamp_float = [&](const char* key, const char* label, float LampConfig::*member, float low, float high) {
      auto entry = Labelled(
          FloatField([=](SceneDocument& s) { return &(s.lamp.*member); }, FixedDomain(low, high), "%.9g"), label);
      const auto base = entry.Constraint;
      entry.Constraint = [=](const SceneDocument& s, bool bg) {
        auto c = base(s, bg);
        c.input_only = true;
        c.compact_exact = true;
        if (std::string(key) == "radius") {
          constexpr const char* kRadiusFormat = "%.3g";
          static_assert(slider_format::FormatIsFineEnough(kRadiusFormat, SliderScale::kSqrt, 0, 1),
                        "Lamp radius readout must resolve its square-root track");
          c.compact_format = kRadiusFormat;
        }
        return c;
      };
      map.emplace(std::string("lamp.") + key, std::move(entry));
    };
    const auto lamp_bool = [&](const char* key, const char* label, bool LampConfig::*member) {
      map.emplace(std::string("lamp.") + key,
                  Labelled(BoolField([=](SceneDocument& s) { return &(s.lamp.*member); }), label));
    };
    lamp_float("altitude", "Altitude (deg)", &LampConfig::altitude, -90, 90);
    lamp_float("distance", "Eye distance (m)", &LampConfig::distance, 0, FLT_MAX);
    lamp_float("radius", "Radius (m)", &LampConfig::radius, 0, FLT_MAX);
    lamp_bool("beam_enabled", "Directional beam", &LampConfig::beam_enabled);
    lamp_float("beam_half_angle", "Half angle (deg)", &LampConfig::beam_half_angle,
               std::numeric_limits<float>::denorm_min(), std::nextafter(180.0f, 0.0f));
    lamp_float("beam_tilt", "Tilt (deg)", &LampConfig::beam_tilt, 0, 180);
    lamp_float("beam_azimuth", "Local azimuth (deg)", &LampConfig::beam_azimuth, -FLT_MAX, FLT_MAX);
    lamp_bool("has_z_min", "Lower bound", &LampConfig::has_z_min);
    lamp_float("z_min", "Lower height above ground (m)", &LampConfig::z_min, -FLT_MAX, FLT_MAX);
    lamp_bool("has_z_max", "Upper bound", &LampConfig::has_z_max);
    lamp_float("z_max", "Upper height above ground (m)", &LampConfig::z_max, -FLT_MAX, FLT_MAX);
    lamp_float("range", "Range (m; 0=unlimited)", &LampConfig::range, 0, FLT_MAX);
    lamp_float("extinction_per_km", "Extinction (/km)", &LampConfig::extinction_per_km, 0, FLT_MAX);
    lamp_float("eye_height", "Eye height (m)", &LampConfig::eye_height, -FLT_MAX, FLT_MAX);
    const auto coordinate = [&](const char* key, const char* label, LampCoordinate axis,
                                std::function<double(const LampConfig&)> read, float low = -FLT_MAX) {
      const std::string path = std::string("lamp.") + key;
      if (map.find(path) == map.end())
        lamp_float(key, label, &LampConfig::distance, low, FLT_MAX);
      auto& entry = map.at(path);
      // Derived coordinates have no writable slot. All hosts submit an intent to the document owner.
      entry.float_slot = nullptr;
      entry.read_float = [=](const SceneDocument& s) { return static_cast<float>(read(s.lamp)); };
      entry.edit_float = [=](SceneDocument& s, float v) {
        if (v == static_cast<float>(read(s.lamp)))
          return false;
        return EditLampCoordinate(s.lamp, axis, v);
      };
    };
    coordinate(
        "ground_distance", "Ground distance (m)", LampCoordinate::kGroundDistance,
        [](const LampConfig& l) { return ReadLampGroundCoordinates(l).distance; }, 0);
    coordinate("height", "Lamp height (m)", LampCoordinate::kHeight,
               [](const LampConfig& l) { return ReadLampGroundCoordinates(l).height; });
    coordinate("eye_height", "Eye height (m)", LampCoordinate::kEyeHeight,
               [](const LampConfig& l) { return l.eye_height; });
    coordinate("altitude", "Altitude (deg)", LampCoordinate::kAltitude, [](const LampConfig& l) { return l.altitude; });
    coordinate("distance", "Eye distance (m)", LampCoordinate::kEyeDistance,
               [](const LampConfig& l) { return l.distance; });
    coordinate("z_min", "Lower height above ground (m)", LampCoordinate::kLowerHeight,
               [](const LampConfig& l) { return ReadLampGroundCoordinates(l).lower_height; });
    coordinate("z_max", "Upper height above ground (m)", LampCoordinate::kUpperHeight,
               [](const LampConfig& l) { return ReadLampGroundCoordinates(l).upper_height; });
    const auto slider = [&](const char* key, float low, float high, const char* short_label,
                            SliderScale scale = SliderScale::kLinear) {
      auto& entry = map.at(std::string("lamp.") + key);
      entry.panel_label = short_label;
      const auto base = entry.Constraint;
      entry.Constraint = [=](const SceneDocument& s, bool bg) {
        auto c = base(s, bg);
        c.scale = scale;
        c.input_only = false;
        c.slider_domain = std::make_pair(low, high);
        return c;
      };
    };
    slider("ground_distance", 0, 100, "Dist. (m)");
    slider("height", -10, 30, "Height (m)");
    slider("distance", 0, 100, "Eye d. (m)");
    slider("altitude", -90, 90, "Alt. (deg)");
    slider("radius", 0, 1, "Radius (m)", SliderScale::kSqrt);
    slider("eye_height", 0, 3, "Eye h. (m)");
    slider("beam_half_angle", 1, 179, "Half (deg)");
    slider("beam_tilt", 0, 180, "Tilt (deg)");
    slider("beam_azimuth", -180, 180, "Az. (deg)");
    slider("z_min", -10, 50, "Lower (m)");
    slider("z_max", -10, 50, "Upper (m)");
    slider("range", 0, 200, "Range (m)");
    slider("extinction_per_km", 0, 10, "Ext. (/km)");
    lamp_bool("aim_at_observer", "Aim at observer", &LampConfig::aim_at_observer);
    map.at("lamp.aim_at_observer").edit_bool = [](SceneDocument& s, bool value) {
      if (!s.use_lamp || !s.lamp.beam_enabled || s.lamp.aim_at_observer == value)
        return false;
      s.lamp.aim_at_observer = value;
      if (value)
        UpdateLampAim(s.lamp);
      else {
        s.lamp.beam_tilt = 0;
        s.lamp.beam_azimuth = 0;
      }
      return true;
    };
    const auto help = [&](const char* key, const char* text) { map.at(std::string("lamp.") + key).help = text; };
    help("ground_distance",
         "Ground distance (m). Move the lamp horizontally; keep lamp height fixed. Drag the track or type an exact "
         "value beyond it.");
    help("height",
         "Lamp height above ground (m). Move the lamp vertically; keep ground distance fixed. Type an exact value, "
         "including negative heights.");
    help("distance",
         "Eye distance (m). Change slant distance; keep altitude fixed. Exact input accepts values beyond the track.");
    help("altitude",
         "Altitude (deg). Change elevation above the eye's horizon; keep eye distance fixed. Exact input includes -90 "
         "and +90.");
    help("radius",
         "Lamp radius (m). 0 is a point source. Drag for fine control near zero or type an exact value; eye distance "
         "must exceed radius.");
    help("eye_height",
         "Eye height above ground (m). Move the eye; keep the world lamp and all layer heights fixed, including "
         "disabled bounds.");
    help("beam_enabled",
         "Toggle directional beam / Omni. Keep stored angles, half angle and follow choice; enabling restores them.");
    help("aim_at_observer",
         "Track lamp/eye movement. Turning follow off resets tilt and local azimuth to 0 (vertical down); half angle "
         "and position stay fixed.");
    help("beam_half_angle",
         "Beam half angle (deg). Change cone width without changing its axis; exact input accepts any angle strictly "
         "between 0 and 180.");
    help("beam_tilt", "Beam tilt (deg). 0 points vertically down, 180 up. Turn off follow to set a fixed axis.");
    help("beam_azimuth",
         "Local beam azimuth (deg). 0 points toward the observer, +90 toward +y. Turn off follow to edit; exact input "
         "keeps full turns.");
    help("has_z_min", "Enable the lower crystal height bound; turning it off keeps its stored height.");
    help("has_z_max", "Enable the upper crystal height bound; turning it off keeps its stored height.");
    help("z_min",
         "Lower crystal height above ground (m). Set the bottom of the layer; keep the upper bound unchanged.");
    help("z_max", "Upper crystal height above ground (m). Set the top of the layer; keep the lower bound unchanged.");
    help("range",
         "Range (m). Limit crystal-to-eye distance (eye-centered radius b), not lamp-to-crystal distance a. 0 is "
         "unlimited; heights constrain the layer separately.");
    help("extinction_per_km",
         "Extinction (/km). Attenuate the total lamp-crystal-eye path a+b, not just eye distance b. 0 means no "
         "attenuation; Range is a separate cutoff.");
    map.emplace("lamp.spectrum", Labelled(SpectrumField(true), "Spectrum"));
    map.emplace("lamp.custom_spectrum", CustomSpectrumField());

    // ---- sim ----
    // Domain, format and scale come from presenter/ray_num_domain.hpp, which the analysis panel's own
    // Rays(M) row reads too; the pairing gate is static_asserted there, beside the one definition,
    // rather than in a local block here like sun.diameter's above (that form fits a single consumer).
    map.emplace(
        "sim.ray_num_millions",
        Labelled(FloatField([](SceneDocument& s) { return &s.sim.ray_num_millions; },
                            FixedDomain(kRayNumMinMillions, kRayNumMaxMillions), kRayNumSliderFmt, kRayNumSliderScale,
                            [](const SceneDocument& s, bool) -> Applicability {
                              if (s.sim.infinite) {
                                return { false, "Infinite rays is on, so no ray total applies." };
                              }
                              return {};
                            }),
                 "Rays(M)"));
    map.emplace("sim.max_hits",
                Labelled(IntField([](SceneDocument& s) { return &s.sim.max_hits; }, 1, 64), "Max hits"));
    map.emplace("sim.infinite", Labelled(BoolField([](SceneDocument& s) { return &s.sim.infinite; }), "Infinite rays"));
    // No main-panel control: the Settings popup's Current-value column is the only place this
    // is edited, so the Summary lists it under "Settings" rather than beside Rays(M). No label
    // either — there is no panel word to agree with, and the popup prints the key path.
    map.emplace("sim.ray_allocation", SettingsPopupOnly(RayAllocationField()));

    // ---- renderer ----
    map.emplace("renderer.lens_type", Labelled(LensTypeField(), "Lens Type"));
    // The one state-dependent domain in the registry, and the reason entries are functions: the
    // upper bound is the lens' own maximum field of view.
    map.emplace("renderer.fov",
                Labelled(FloatField([](SceneDocument& s) { return &s.renderer.fov; },
                                    [](const SceneDocument& s) {
                                      return std::pair<float, float>(
                                          1.0f, LUMICE_MaxFov(static_cast<LUMICE_LensType>(s.renderer.lens_type)));
                                    },
                                    "%.0f", SliderScale::kLinear, NotUnderFullSky),
                         "FOV"));
    map.emplace("renderer.elevation",
                Labelled(UnlocksLookAtOnEdit(FloatField([](SceneDocument& s) { return &s.renderer.elevation; },
                                                        [](const SceneDocument& s) {
                                                          // Globe clamps one degree short of the pole, where the view
                                                          // matrix degenerates.
                                                          const float limit =
                                                              (s.renderer.lens_type == kLensTypeGlobe) ? 89.0f : 90.0f;
                                                          return std::pair<float, float>(-limit, limit);
                                                        },
                                                        "%.2f", SliderScale::kLinear, NotUnderFullSky)),
                         "Elevation"));
    map.emplace("renderer.azimuth",
                Labelled(UnlocksLookAtOnEdit(FloatField([](SceneDocument& s) { return &s.renderer.azimuth; },
                                                        FixedDomain(-180.0f, 180.0f), "%.2f", SliderScale::kLinear,
                                                        NotUnderFullSky)),
                         "Azimuth"));
    map.emplace("renderer.roll",
                Labelled(FloatField([](SceneDocument& s) { return &s.renderer.roll; }, FixedDomain(-180.0f, 180.0f),
                                    "%.2f", SliderScale::kLinear, NotUnderFullSkyOrGlobe),
                         "Roll"));
    map.emplace("renderer.sim_resolution", Labelled(SimResolutionField(), "Resolution"));
    // "Visible" is NOT a word the panel prints: the control is three RadioButtons (Upper / Full /
    // Lower) under a SeparatorText("Visibility") that names the whole group, so there is no single
    // widget label for PanelLabel to build from and app_panels.cpp does not read this one. The
    // Summary still needs a word for the row; this is it, chosen here rather than spelled from the
    // key so the choice is visible. test_config_summary_labels.cpp excludes exactly this key from
    // its "every declared label is the panel's literal" scan (kExcludedFromLabelParityCheck).
    map.emplace("renderer.visible", Labelled(ComboField([](SceneDocument& s) { return &s.renderer.visible; },
                                                        kVisibleNames, kVisibleCount, NotUnderFullSky),
                                             "Visible"));
    map.emplace("renderer.front",
                Labelled(BoolField([](SceneDocument& s) { return &s.renderer.front; }, WhenFrontClipApplies,
                                   [](const SceneDocument& s, bool stored) {
                                     return EffectiveFrontForLens(s.renderer.lens_type, stored);
                                   }),
                         "Front"));
    // Globe only; 0 is the camera-facing hemisphere only. The value is exponential fog's
    // characteristic length (weight exp(-depth / fade)), and fog has no range at which the far side
    // is "fully shown", so the top is set by what can still be seen changing: the deepest far-side
    // point sits (D + 1) - sqrt(D^2 - 1) ~ 1.127 behind the silhouette at D = kGlobeCameraD = 4, and
    // at 2.0 it already carries exp(-1.127 / 2) ~ 0.57 of its light. Rendered side by side at
    // 0.8 / 1.2 / 2.0 the last step is barely visible, so going higher buys nothing a user could
    // see. An aesthetic setting (the owner reviews the comparison sheet), not a derived bound.
    map.emplace("renderer.globe_back_fade",
                Labelled(FloatField([](SceneDocument& s) { return &s.renderer.globe_back_fade; },
                                    FixedDomain(0.0f, 2.0f), "%.2f", SliderScale::kLinear, GlobeBackFadeNote),
                         "Back fade"));
    // `background` now HAS a main-UI control (Display > Rendering, beside EV), so this row is its
    // second editor — the one the defaults panel needs in order to edit a personal default without
    // a document open.
    //
    // Gated on the tone, in opposite directions, so that the main UI's "show one swatch or the
    // other" and the Summary's "print one row or the other" both read the same bit (see the two
    // gates' comment above).
    map.emplace(
        "renderer.background",
        Labelled(ColorField([](SceneDocument& s) { return s.renderer.background; }, GroundColourNote), "Sky Color"));
    // The print mode's ground colour, registered beside `background` because it is the same kind of
    // field on both counts: a colour, and one whose editor the defaults panel needs in order to set
    // a personal default with no document open.
    map.emplace(
        "renderer.paper",
        Labelled(ColorField([](SceneDocument& s) { return s.renderer.paper; }, PaperColourNote), "Paper Color"));
    // No `renderer.ray_color` row: the GUI has no tint control anywhere (owner-decided — see
    // SceneDocument::RenderConfig::ray_color's own comment), so there is nothing here to register an
    // editor for.
    // Domain widened from the historical [-6, +6] because absolute exposure mode removed the
    // auto half of the budget. Under relative mode the reachable exposure is manual EV stacked on
    // top of `ev_auto`, so +-6 of manual travel sat on a moving anchor; under absolute mode the
    // anchor is the emitted energy and the manual slider is the ONLY term, so it has to span the
    // whole spread of scenes on its own. The spread was measured, not guessed: replaying the
    // 25-scene gold corpus under the absolute denominator, the manual EV that brings each scene to
    // the same displayed brightness lands in [-7.75, +5.48], and a sparse 77halo-class scene
    // folded onto the same calibration wants +14.67. [-8, +16] covers both with a little headroom
    // on the bright end; anything narrower than [-8, +6] clips corpus scenes outright.
    //
    // Unrelated to `ev_anchor.hpp`'s own std::clamp(ev, -6, 6) inside ComputeEvAuto — that bounds
    // the auto anchor's internal output, this bounds the manual slider's UI domain. The two
    // sharing the number 6 historically was a coincidence, not a coupling.
    map.emplace("renderer.exposure_offset",
                Labelled(FloatField([](SceneDocument& s) { return &s.renderer.exposure_offset; },
                                    FixedDomain(-8.0f, 16.0f), "%.1f"),
                         "EV"));
    map.emplace("renderer.ev_mode",
                Labelled(ComboField([](SceneDocument& s) { return &s.renderer.ev_mode; }, kEvModeNames, kEvModeCount),
                         "EV Anchor"));
    map.emplace(
        "renderer.tone",
        Labelled(ComboField([](SceneDocument& s) { return &s.renderer.tone; }, kToneNames, kToneCount), "Mode"));
    map.emplace("renderer.display_mode",
                Labelled(ComboField([](SceneDocument& s) { return &s.renderer.display_mode; }, kDisplayModeNames,
                                    kDisplayModeCount, DisplayModeUnderScreenTone),
                         "Show As"));

    // ---- aspect ratio ----
    map.emplace("aspect_ratio", AspectPresetField());
    map.emplace("aspect_portrait",
                BoolField([](SceneDocument& s) { return &s.aspect_portrait; },
                          [](const SceneDocument& s, bool) -> Applicability {
                            if (s.aspect_preset == AspectPreset::kFree || s.aspect_preset == AspectPreset::k1x1 ||
                                s.aspect_preset == AspectPreset::kMatchBg) {
                              return { true, nullptr,
                                       "This aspect preset has no portrait/landscape orientation, so "
                                       "the choice is stored but not used right now. It applies under "
                                       "a flippable preset." };
                            }
                            return {};
                          }));

    // ---- background image ----
    map.emplace("bg_path", BackgroundPathField());
    map.emplace("bg_show", BoolField([](SceneDocument& s) { return &s.bg_show; }, WhenBackgroundLoaded));
    map.emplace("bg_alpha", FloatField([](SceneDocument& s) { return &s.bg_alpha; }, FixedDomain(0.0f, 1.0f), "%.2f",
                                       SliderScale::kLinear, WhenBackgroundShown));
    // Pan is measured in texture widths/heights (see ComputeBgUvTransform), so +-2 lets the user
    // push the image two full frames off-centre in either direction — comfortably past any real
    // crop, while still short enough that the slider's travel is usable at photo-alignment
    // precision. Zoom is multiplicative, hence kLog: a drag from 1.0 to 2.0 should cover the same
    // slider distance as one from 0.5 to 1.0, and kLog additionally requires min_val > 0.
    // All three share bg_alpha's WhenBackgroundShown gate, so "can I move the background" answers
    // the same in the panel and on the canvas.
    map.emplace("bg_offset_x", FloatField([](SceneDocument& s) { return &s.bg_offset_x; },
                                          FixedDomain(kBackgroundOffsetMin, kBackgroundOffsetMax), "%.3f",
                                          SliderScale::kLinear, WhenBackgroundShown));
    map.emplace("bg_offset_y", FloatField([](SceneDocument& s) { return &s.bg_offset_y; },
                                          FixedDomain(kBackgroundOffsetMin, kBackgroundOffsetMax), "%.3f",
                                          SliderScale::kLinear, WhenBackgroundShown));
    map.emplace("bg_scale", FloatField([](SceneDocument& s) { return &s.bg_scale; },
                                       FixedDomain(kBackgroundScaleMin, kBackgroundScaleMax), "%.2f", SliderScale::kLog,
                                       WhenBackgroundShown));

    // ---- auxiliary line overlay ----
    map.emplace("overlay_horizon_line", BoolField([](SceneDocument& s) { return &s.show_horizon_line; }));
    map.emplace("overlay_horizon_label", BoolField([](SceneDocument& s) { return &s.show_horizon_label; }));
    map.emplace("overlay_grid_line", BoolField([](SceneDocument& s) { return &s.show_grid_line; }));
    map.emplace("overlay_grid_label", BoolField([](SceneDocument& s) { return &s.show_grid_label; }));
    map.emplace("overlay_sun_circles_line", BoolField([](SceneDocument& s) { return &s.show_sun_circles_line; }));
    map.emplace("overlay_sun_circles_label", BoolField([](SceneDocument& s) { return &s.show_sun_circles_label; }));
    map.emplace("overlay_horizon_color",
                ColorField([](SceneDocument& s) { return s.horizon_color; }, NotUnderPrintMode));
    map.emplace("overlay_grid_color", ColorField([](SceneDocument& s) { return s.grid_color; }, NotUnderPrintMode));
    map.emplace("overlay_sun_circles_color",
                ColorField([](SceneDocument& s) { return s.sun_circles_color; }, NotUnderPrintMode));
    map.emplace("overlay_horizon_alpha",
                FloatField([](SceneDocument& s) { return &s.horizon_alpha; }, FixedDomain(0.0f, 1.0f), "%.2f"));
    map.emplace("overlay_grid_alpha",
                FloatField([](SceneDocument& s) { return &s.grid_alpha; }, FixedDomain(0.0f, 1.0f), "%.2f"));
    map.emplace("overlay_sun_circles_alpha",
                FloatField([](SceneDocument& s) { return &s.sun_circles_alpha; }, FixedDomain(0.0f, 1.0f), "%.2f"));
    // The sun circles' angle list — the editor is the overlay section's own (see
    // CircleAngleListField above).
    map.emplace("overlay_sun_circle_angles", Special(FieldControl::kSunAngles, FieldEditorKind::kListEditor));
    // The axis-referenced ring family: the same four editors the sun circles get, under the same
    // print gate on the colour (doc/rendering/print-mode-subtractive-ink.md §7 instance 4 is the annotation
    // colour fields, and this is one). Its angle list is the third deliberately unregistered leaf
    // (see the header); its section fold state is registered further down beside the markers'.
    map.emplace("overlay_view_dist_line", BoolField([](SceneDocument& s) { return &s.show_view_dist_line; }));
    map.emplace("overlay_view_dist_label", BoolField([](SceneDocument& s) { return &s.show_view_dist_label; }));
    map.emplace("overlay_view_dist_color",
                ColorField([](SceneDocument& s) { return s.view_dist_color; }, NotUnderPrintMode));
    map.emplace("overlay_view_dist_alpha",
                FloatField([](SceneDocument& s) { return &s.view_dist_alpha; }, FixedDomain(0.0f, 1.0f), "%.2f"));
    // The axis-referenced ring family's angle list, behind the same editor as the sun circles'.
    map.emplace("overlay_view_dist_angles", Special(FieldControl::kViewAngles, FieldEditorKind::kListEditor));
    // The reference-point markers: three entries per marker, registered in a LOOP rather than
    // written out eighteen times. The accessors capture the marker's index and the key comes from
    // MarkerFieldKey — the same function file_io.cpp writes and reads the document with — so the
    // registry and the serializer cannot drift into two spellings of one key.
    //
    // The four families above are still spelled out one by one, and deliberately: they have four
    // different SceneDocument field names and no index to loop over. This block loops because the state
    // it edits IS an array.
    for (int i = 0; i < LUMICE_ANNOTATION_MARKER_COUNT; ++i) {
      map.emplace(MarkerFieldKey(i, MarkerKeyPart::kLine),
                  BoolField([i](SceneDocument& s) { return &s.markers[i].show; }));
      map.emplace(MarkerFieldKey(i, MarkerKeyPart::kLabel),
                  BoolField([i](SceneDocument& s) { return &s.markers[i].label; }));
      map.emplace(MarkerFieldKey(i, MarkerKeyPart::kColor),
                  ColorField([i](SceneDocument& s) { return s.markers[i].color; }, NotUnderPrintMode));
    }
    // Family-wide, so outside the loop — one alpha and one radius for all six, mirroring both
    // SceneDocument and LUMICE_RenderParam. Domains unchanged from the pair these generalize.
    map.emplace(kMarkersAlphaKey,
                FloatField([](SceneDocument& s) { return &s.markers_alpha; }, FixedDomain(0.0f, 1.0f), "%.2f"));
    map.emplace(kMarkersRadiusKey,
                FloatField([](SceneDocument& s) { return &s.markers_radius_px; }, FixedDomain(2.0f, 20.0f), "%.1f px"));
    map.emplace(kMarkersSectionOpenKey, BoolField([](SceneDocument& s) { return &s.markers_section_open; }));
    map.emplace(kAngularDistSectionOpenKey, BoolField([](SceneDocument& s) { return &s.angular_dist_section_open; }));
    map.emplace("overlay_lens_border_line", BoolField([](SceneDocument& s) { return &s.show_lens_border_line; }));
    // The colour below IS in the annotation colour category of doc/rendering/print-mode-subtractive-ink.md
    // §7 instance 4 — it is drawn through the preview shader's blendAnnotationColor, whose print branch
    // multiplies by ink coverage and never reads the hue — so it takes the family gate. The section did not
    // always list the lens border, and this entry once carried a note declining the gate; the document moved
    // first (PR #500 put the lens border into the instance-4 enumeration and recorded the still-editable
    // control as a known deviation), and this entry follows it. The boundary rule itself is unchanged: it
    // comes from the document, not from a sense of consistency with the neighbours. The two companions here
    // stay ungated because print still consumes both — the branch's alpha IS the ink coverage, and the switch
    // above still turns the border off.
    map.emplace("overlay_lens_border_color",
                ColorField([](SceneDocument& s) { return s.lens_border_color; }, NotUnderPrintMode));
    map.emplace("overlay_lens_border_alpha",
                FloatField([](SceneDocument& s) { return &s.lens_border_alpha; }, FixedDomain(0.0f, 1.0f), "%.2f"));

    // ---- panel state ----
    map.emplace("right_panel_collapsed", BoolField([](SceneDocument& s) { return &s.right_panel_collapsed; }));
    map.emplace("modal_layout_vertical", BoolField([](SceneDocument& s) { return &s.modal_layout_compact; }));

    for (auto& item : map) {
      const auto key = item.first;
      auto& field = item.second;
      if (key.rfind("lamp.", 0) != 0 && key.rfind("sun.", 0) != 0)
        continue;
      const auto constraint = field.Constraint;
      field.Constraint = [=](const SceneDocument& s, bool bg) {
        auto c = constraint(s, bg);
        if ((key.rfind("lamp.", 0) == 0) != s.use_lamp) {
          c.enabled = false;
          c.disabled_reason = "Stored for the other light source. Switch Sun / Lamp to edit it; all values are kept.";
          return c;
        }
        if (s.lamp.aim_at_observer && (key == "lamp.beam_tilt" || key == "lamp.beam_azimuth")) {
          c.enabled = false;
          c.disabled_reason = "Aim at observer owns the direction. Turn it off to edit fixed angles.";
        }
        if ((((key.rfind("lamp.beam_", 0) == 0 && key != "lamp.beam_enabled") || key == "lamp.aim_at_observer") &&
             !s.lamp.beam_enabled) ||
            (key == "lamp.z_min" && !s.lamp.has_z_min) || (key == "lamp.z_max" && !s.lamp.has_z_max)) {
          c.enabled = false;
          c.disabled_reason = "Enable this beam or height bound to edit it. The stored value is kept.";
        }
        if ((key == "lamp.radius" || key == "lamp.distance") && s.lamp.distance <= s.lamp.radius)
          c.inactive_note = "Invalid geometry: eye distance must exceed lamp radius. Values kept; correct before Run.";
        if ((key == "lamp.z_min" || key == "lamp.z_max") && s.lamp.has_z_min && s.lamp.has_z_max &&
            s.lamp.z_min > s.lamp.z_max)
          c.inactive_note = "Invalid layer order: lower height exceeds upper height. Values kept; correct before Run.";
        return c;
      };
    }
    return map;
  }();
  return kRegistry;
}

}  // namespace

const std::array<LampBeamPreset, 4>& LampBeamPresets() {
  static const std::array<LampBeamPreset, 4> presets{
    { { "down", "Down 90", true, "Enable a downward cone: tilt 0, local azimuth 0, half angle 90 deg." },
      { "street", "Street 70", true, "Enable a downward street beam: tilt 0, local azimuth 0, half angle 70 deg." },
      { "up", "Up 90", true, "Enable an upward cone: tilt 180, local azimuth 0, half angle 90 deg." },
      { "spot", "Spot 20", false,
        "Enable the beam and set half angle to 20 deg; keep its direction and follow choice." } }
  };
  return presets;
}
bool CanApplyLampBeamPreset(const SceneDocument& scene, const LampBeamPreset& preset) {
  return scene.use_lamp && (!preset.sets_direction || !scene.lamp.aim_at_observer);
}
bool ApplyLampBeamPreset(SceneDocument& scene, const std::string& key) {
  for (const auto& preset : LampBeamPresets()) {
    if (key != preset.key || !CanApplyLampBeamPreset(scene, preset))
      continue;
    auto next = scene.lamp;
    next.beam_enabled = true;
    next.beam_half_angle = key == "spot" ? 20 : key == "street" ? 70 : 90;
    if (preset.sets_direction) {
      next.beam_tilt = key == "up" ? 180 : 0;
      next.beam_azimuth = 0;
    }
    if (next == scene.lamp)
      return false;
    scene.lamp = std::move(next);
    return true;
  }
  return false;
}

const FieldSchemaEntry* FindFieldSchema(const std::string& key_path) {
  const auto& registry = Registry();
  const auto it = registry.find(key_path);
  return it != registry.end() ? &it->second : nullptr;
}

FieldEditorConstraint SchemaConstraintFor(const std::string& key_path, const SceneDocument& state,
                                          bool background_loaded) {
  const FieldSchemaEntry* entry = FindFieldSchema(key_path);
  if (entry == nullptr) {
    // Not an assert: the gate has to hold in the release build the GUI actually ships, where NDEBUG
    // would strip one and leave a null dereference with no diagnostic in its place.
    FatalAbort("field editor registry has no entry for key path \"%s\"", key_path.c_str());
  }
  return entry->Constraint(state, background_loaded);
}

const char* LabelFor(const std::string& key_path) {
  const FieldSchemaEntry* entry = FindFieldSchema(key_path);
  return entry != nullptr ? entry->label : nullptr;
}

std::string PanelLabel(const std::string& key_path, const char* id) {
  const char* label = LabelFor(key_path);
  if (label == nullptr) {
    // Same reasoning as ConstraintFor's abort: the caller is a widget call site naming a field it
    // ships a control for, so a miss is a typo or an entry that lost its label.
    FatalAbort("field editor registry declares no label for key path \"%s\"", key_path.c_str());
  }
  std::string out = label;
  if (id != nullptr && *id != '\0') {
    out += "##";
    out += id;
  }
  return out;
}

std::vector<std::string> RegisteredFieldEditorKeyPaths() {
  const auto& registry = Registry();
  std::vector<std::string> keys;
  keys.reserve(registry.size());
  for (const auto& [key, entry] : registry) {
    keys.push_back(key);
  }
  std::sort(keys.begin(), keys.end());
  return keys;
}

}  // namespace lumice::gui
