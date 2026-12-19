#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "presenter/armed_mode.hpp"
#include "presenter/scene_constants.hpp"
#include "util/contrast_headroom.hpp"


namespace lumice::gui {
// Layer / Entry numbers as the USER sees them. The stored indices are 0-based everywhere (they are
// vector subscripts); every user-visible rendering of them is 1-based. Both directions of the
// conversion belong to exactly one function each.
inline int DisplayLayerNumber(int layer_idx) {
  return layer_idx + 1;
}
inline int DisplayEntryNumber(int entry_idx) {
  return entry_idx + 1;
}


enum ShapeScalarSlot {
  kShapeScalarHeight,
  kShapeScalarUpperH,
  kShapeScalarPrismH,
  kShapeScalarLowerH,
  kShapeScalarFace0,
  kShapeScalarCount = kShapeScalarFace0 + 6
};
inline constexpr int kDocumentTonePrint = 1, kDocumentChannelBr = 1;
inline constexpr int kDocumentColorDominant = 0, kDocumentColorAdditive = 1, kDocumentColorPainter = 2;
inline constexpr int kDocumentCombineAny = 0, kDocumentCombineAll = 1, kDocumentCombineDnf = 2;


// IDs are document-local values, never positions. Exclusive Colors persists
// addressable entry IDs as population bindings.
template <typename Tag>
struct EntityId {
  uint64_t value = 0;
  constexpr EntityId() = default;
  explicit constexpr EntityId(uint64_t v) : value(v) {}
  friend bool operator==(EntityId a, EntityId b) { return a.value == b.value; }
  friend bool operator!=(EntityId a, EntityId b) { return !(a == b); }
  friend bool operator<(EntityId a, EntityId b) { return a.value < b.value; }
};
using EntryId = EntityId<struct EntryTag>;
using LayerId = EntityId<struct LayerTag>;
using CrystalId = EntityId<struct CrystalTag>;
using FilterId = EntityId<struct FilterTag>;

// Monotonic keys preserve insertion order and never reuse an erased slot. Integer-key
// adapters keep the GUI's existing wire-facing references working during shell migration.
template <typename Id, typename T>
class StableIdPool {
 public:
  template <bool Const>
  class ValueIterator {
    using Base = std::conditional_t<Const, typename std::map<uint64_t, T>::const_iterator,
                                    typename std::map<uint64_t, T>::iterator>;
    Base it_;

   public:
    using iterator_category = std::forward_iterator_tag;
    using value_type = T;
    using difference_type = std::ptrdiff_t;
    using reference = std::conditional_t<Const, const T&, T&>;
    using pointer = std::conditional_t<Const, const T*, T*>;
    explicit ValueIterator(Base it) : it_(it) {}
    reference operator*() const { return it_->second; }
    pointer operator->() const { return &it_->second; }
    ValueIterator& operator++() {
      ++it_;
      return *this;
    }
    ValueIterator operator++(int) {
      auto copy = *this;
      ++*this;
      return copy;
    }
    bool operator==(ValueIterator rhs) const { return it_ == rhs.it_; }
    bool operator!=(ValueIterator rhs) const { return !(*this == rhs); }
  };
  StableIdPool() = default;
  StableIdPool(std::initializer_list<T> values) {
    for (const auto& v : values)
      Insert(v);
  }
  StableIdPool(const std::vector<T>& values) {
    for (const auto& v : values)
      Insert(v);
  }
  Id Insert(T value) {
    if (next_key_ == std::numeric_limits<int>::max()) {
      throw std::length_error("Stable ID pool exhausted its wire-facing key space");
    }
    const int key = next_key_++;
    slots_.emplace(key, std::move(value));
    return Id{ static_cast<uint64_t>(key) };
  }
  bool Erase(Id id) { return slots_.erase(id.value) != 0; }
  bool Contains(Id id) const { return slots_.count(id.value) != 0; }
  bool Contains(int key) const { return slots_.count(key) != 0; }
  int NextKey() const { return next_key_; }
  std::vector<Id> Keys() const {
    std::vector<Id> ids;
    for (const auto& slot : slots_) {
      ids.emplace_back(static_cast<uint64_t>(slot.first));
    }
    return ids;
  }
  T& operator[](Id id) { return slots_.at(id.value); }
  const T& operator[](Id id) const { return slots_.at(id.value); }
  T& operator[](int key) { return slots_.at(key); }
  const T& operator[](int key) const { return slots_.at(key); }
  T& at(int key) { return slots_.at(key); }
  const T& at(int key) const { return slots_.at(key); }
  size_t size() const { return slots_.size(); }
  bool empty() const { return slots_.empty(); }
  auto begin() { return ValueIterator<false>{ slots_.begin() }; }
  auto end() { return ValueIterator<false>{ slots_.end() }; }
  auto begin() const { return ValueIterator<true>{ slots_.begin() }; }
  auto end() const { return ValueIterator<true>{ slots_.end() }; }
  std::vector<T> Values() const { return { begin(), end() }; }
  void clear() {
    slots_.clear();
    next_key_ = 0;
  }
  void push_back(T value) { Insert(std::move(value)); }
  template <typename... Args>
  T& emplace_back(Args&&... args) {
    auto id = Insert(T(std::forward<Args>(args)...));
    return (*this)[id];
  }
  T& back() { return slots_.rbegin()->second; }
  const T& back() const { return slots_.rbegin()->second; }
  void assign(size_t count, const T& value) {
    clear();
    while (count--)
      Insert(value);
  }
  friend bool operator==(const StableIdPool& a, const StableIdPool& b) { return a.slots_ == b.slots_; }
  friend bool operator!=(const StableIdPool& a, const StableIdPool& b) { return !(a == b); }

 private:
  std::map<uint64_t, T> slots_;
  int next_key_ = 0;
};


enum class CrystalType { kPrism, kPyramid };

enum class AxisDistType { kGauss, kUniform, kZigzag, kLaplacian, kGaussLegacy, kCount };


struct AxisDist {
  AxisDistType type = AxisDistType::kUniform;
  float mean = 0.0f;
  float std = 0.0f;

  friend bool operator==(const AxisDist& a, const AxisDist& b) {
    return a.type == b.type && a.mean == b.mean && a.std == b.std;
  }
  friend bool operator!=(const AxisDist& a, const AxisDist& b) { return !(a == b); }
};

enum class AxisPreset { kColumn, kPlate, kParry, kLowitz, kRandom, kCustom };

enum class ShapeDistType {
  kNoRandom = 0,
  kUniform = 1,
  kGauss = 2,
  kZigzag = 3,
  kLaplacian = 4,
  kGaussLegacy = 5,
  kCount = 6
};

struct ShapeDist {
  ShapeDistType type = ShapeDistType::kNoRandom;
  float center = 0.0f;
  float spread = 0.0f;

  int sync_group = 0;

  ShapeDist() = default;
  ShapeDist(ShapeDistType t, float c, float s) : type(t), center(c), spread(s) {}

  ShapeDist(float v) : center(v) {}

  friend bool operator==(const ShapeDist& a, const ShapeDist& b) {
    return a.type == b.type && a.center == b.center && a.spread == b.spread && a.sync_group == b.sync_group;
  }
  friend bool operator!=(const ShapeDist& a, const ShapeDist& b) { return !(a == b); }
};


struct CrystalConfig {
  std::string name;
  CrystalType type = CrystalType::kPrism;

  ShapeDist height = 1.0f;

  ShapeDist prism_h = 1.0f;
  ShapeDist upper_h = 0.2f;
  ShapeDist lower_h = 0.2f;

  float upper_alpha = 28.0f;
  float lower_alpha = 28.0f;

  ShapeDist face_distance[6] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };

  AxisDist zenith{ AxisDistType::kUniform, 0.0f, 360.0f };
  AxisDist azimuth{ AxisDistType::kUniform, 0.0f, 360.0f };
  AxisDist roll{ AxisDistType::kUniform, 0.0f, 360.0f };

  AxisPreset axis_preset = AxisPreset::kRandom;

  friend bool operator==(const CrystalConfig& a, const CrystalConfig& b) {
    return a.name == b.name && a.type == b.type && a.height == b.height && a.prism_h == b.prism_h &&
           a.upper_h == b.upper_h && a.lower_h == b.lower_h && a.upper_alpha == b.upper_alpha &&
           a.lower_alpha == b.lower_alpha &&
           std::equal(std::begin(a.face_distance), std::end(a.face_distance), std::begin(b.face_distance)) &&
           a.zenith == b.zenith && a.azimuth == b.azimuth && a.roll == b.roll && a.axis_preset == b.axis_preset;
  }
  friend bool operator!=(const CrystalConfig& a, const CrystalConfig& b) { return !(a == b); }
};

inline const ShapeDist& ShapeScalarAt(const CrystalConfig& c, int slot) {
  switch (slot) {
    case kShapeScalarHeight:
      return c.height;
    case kShapeScalarUpperH:
      return c.upper_h;
    case kShapeScalarPrismH:
      return c.prism_h;
    case kShapeScalarLowerH:
      return c.lower_h;
    default:
      assert(slot >= kShapeScalarFace0 && slot < kShapeScalarCount);
      return c.face_distance[slot - kShapeScalarFace0];
  }
}
inline ShapeDist& ShapeScalarAt(CrystalConfig& c, int slot) {
  return const_cast<ShapeDist&>(ShapeScalarAt(static_cast<const CrystalConfig&>(c), slot));
}

inline void FillSyncGroupArray(const CrystalConfig& c, int sync_group[kShapeScalarCount]) {
  for (int slot = 0; slot < kShapeScalarCount; slot++) {
    sync_group[slot] = ShapeScalarAt(c, slot).sync_group;
  }
}

inline void ApplySyncGroupArray(const int sync_group[kShapeScalarCount], CrystalConfig& c) {
  for (int slot = 0; slot < kShapeScalarCount; slot++) {
    ShapeScalarAt(c, slot).sync_group = sync_group[slot];
  }
}

inline const char* const kFilterActionNames[] = { "Filter In", "Filter Out" };
constexpr int kFilterActionCount = 2;

constexpr char kRaypathSep = '-';
constexpr const char* kRaypathSepStr = "-";

struct RaypathParams {
  std::string raypath_text;

  friend bool operator==(const RaypathParams& a, const RaypathParams& b) { return a.raypath_text == b.raypath_text; }
  friend bool operator!=(const RaypathParams& a, const RaypathParams& b) { return !(a == b); }
};

struct EntryExitParams {
  std::string entry_text;
  std::string exit_text;

  int length_mode = 0;
  int min_len = 1;
  int max_len = 1;

  friend bool operator==(const EntryExitParams& a, const EntryExitParams& b) {
    return a.entry_text == b.entry_text && a.exit_text == b.exit_text && a.length_mode == b.length_mode &&
           a.min_len == b.min_len && a.max_len == b.max_len;
  }
  friend bool operator!=(const EntryExitParams& a, const EntryExitParams& b) { return !(a == b); }
};

using Factor = std::variant<RaypathParams, EntryExitParams>;

inline std::string FormatEntryExitFactorText(const EntryExitParams& ep, bool omit_wildcard_entry = false) {
  std::string out;
  const auto append = [&](const std::string& part) {
    if (!out.empty())
      out += " & ";
    out += part;
  };
  if (!omit_wildcard_entry || !ep.entry_text.empty())
    append("entry:" + ep.entry_text);
  if (!ep.exit_text.empty())
    append("exit:" + ep.exit_text);
  if (ep.length_mode == 1) {
    append("len:" + std::to_string(ep.min_len));
  } else if (ep.length_mode == 2) {
    append("len:<=" + std::to_string(ep.max_len));
  } else if (ep.length_mode == 3) {
    append("len:" + std::to_string(ep.min_len) + "-" + std::to_string(ep.max_len));
  }
  return out;
}

// Solo temporarily overrides the saved choices without moving or copying rows.
struct FilterParticipation {
  bool enabled = true;
  bool solo = false;
  // An omitted Solo draft leaves an all-off selection with these switches recoverable.
  bool restore_enabled = false;

  bool Selected(bool any_solo) const { return any_solo ? solo : enabled; }
  friend bool operator==(FilterParticipation a, FilterParticipation b) {
    return a.enabled == b.enabled && a.solo == b.solo && a.restore_enabled == b.restore_enabled;
  }
};

template <typename Rows>
bool HasFilterSolo(const Rows& rows) {
  return std::any_of(rows.begin(), rows.end(), [](const auto& row) { return row.participation.solo; });
}

template <typename Rows>
void CommitFilterSolo(Rows& rows) {
  if (!HasFilterSolo(rows)) {
    return;
  }
  // Exclude extends the current selection without discarding pending restoration.
  for (auto& row : rows) {
    row.participation.enabled = row.participation.solo;
    row.participation.solo = false;
  }
}

template <typename Rows>
void RestoreFilterSelection(Rows& rows) {
  for (auto& row : rows) {
    row.participation = { row.participation.enabled || row.participation.restore_enabled, false };
  }
}

// Raw editor text and compiled semantics have distinct lifetimes; an invalid draft has no factors.
struct SummandText {
  std::string text;
  std::vector<Factor> factors;

  FilterParticipation participation{};
  bool Active(bool any_solo) const { return participation.Selected(any_solo) && !factors.empty(); }
  friend bool operator==(const SummandText& a, const SummandText& b) {
    return a.text == b.text && a.participation == b.participation;
  }
  friend bool operator!=(const SummandText& a, const SummandText& b) { return !(a == b); }
};

using SumOfProducts = std::vector<SummandText>;

struct FilterConfig {
  std::string name;
  int action = 0;
  bool sym_p = true;
  bool sym_b = true;
  bool sym_d = true;
  SumOfProducts param;

  bool IsDegenerateSingleFactor() const { return param.size() == 1 && param[0].factors.size() == 1; }
  bool IsRaypath() const {
    return IsDegenerateSingleFactor() && std::holds_alternative<RaypathParams>(param[0].factors[0]);
  }
  bool IsEntryExit() const {
    return IsDegenerateSingleFactor() && std::holds_alternative<EntryExitParams>(param[0].factors[0]);
  }
  const Factor& DegenerateFactor() const {
    assert(IsDegenerateSingleFactor() && "FilterConfig::DegenerateFactor() called on non-degenerate SoP");
    return param[0].factors[0];
  }
  const std::string& RaypathText() const {
    assert(IsRaypath() && "FilterConfig::RaypathText() called on non-raypath degenerate factor");
    return std::get<RaypathParams>(param[0].factors[0]).raypath_text;
  }
  std::string& MutableRaypathText() {
    assert(IsRaypath() && "FilterConfig::MutableRaypathText() called on non-raypath degenerate factor");
    return std::get<RaypathParams>(param[0].factors[0]).raypath_text;
  }
  const EntryExitParams& EntryExitParamsValue() const {
    assert(IsEntryExit() && "FilterConfig::EntryExitParamsValue() called on non-EE degenerate factor");
    return std::get<EntryExitParams>(param[0].factors[0]);
  }

  void SetRaypath(RaypathParams rp) {
    param.assign(1, SummandText{ rp.raypath_text, std::vector<Factor>{ Factor{ std::move(rp) } } });
  }
  void SetEntryExit(EntryExitParams ep) {
    std::string text = FormatEntryExitFactorText(ep);
    param.assign(1, SummandText{ std::move(text), std::vector<Factor>{ Factor{ std::move(ep) } } });
  }

  friend bool operator==(const FilterConfig& a, const FilterConfig& b) {
    return a.name == b.name && a.action == b.action && a.sym_p == b.sym_p && a.sym_b == b.sym_b && a.sym_d == b.sym_d &&
           a.param == b.param;
  }
  friend bool operator!=(const FilterConfig& a, const FilterConfig& b) { return !(a == b); }
};

// Identity is compared separately from executable values for exclusive Colors.
struct EntryCard {
  int crystal_id = 0;
  std::optional<int> filter_id;
  float proportion = 100.0f;

  bool enabled = true;
  EntryId id;

  // An imported UINT32_MAX population can push the document allocator beyond
  // the wire range. Such local entries are unnamed, never wrapped or reused.
  uint32_t PopulationId() const { return id.value <= UINT32_MAX ? static_cast<uint32_t>(id.value) : 0; }

  friend bool operator==(const EntryCard& a, const EntryCard& b) {
    return a.crystal_id == b.crystal_id && a.filter_id == b.filter_id && a.proportion == b.proportion &&
           a.enabled == b.enabled;
  }
  friend bool operator!=(const EntryCard& a, const EntryCard& b) { return !(a == b); }
};


struct Layer {
  float probability = 0.0f;
  std::vector<EntryCard> entries;
  LayerId id;

  friend bool operator==(const Layer& a, const Layer& b) {
    return a.probability == b.probability && a.entries == b.entries;
  }
  friend bool operator!=(const Layer& a, const Layer& b) { return !(a == b); }
};


// Aspect ratio presets for preview window
enum class AspectPreset { kFree, k16x9, k3x2, k4x3, k1x1, k2x1, kMatchBg };
inline const char* const kAspectPresetNames[] = { "Free", "16:9", "3:2", "4:3", "1:1", "2:1", "Match Background" };
constexpr int kAspectPresetCount = 7;
static_assert(sizeof(kAspectPresetNames) / sizeof(kAspectPresetNames[0]) == kAspectPresetCount,
              "kAspectPresetNames must match kAspectPresetCount");

// Width / height of a preset, or 0 for the two presets that do not name a ratio at all: kFree is
// whatever the user dragged the window to, and kMatchBg is whatever the loaded background image
// happens to be. Callers key off `== 0` to mean "this preset states no ratio" rather than treating
// it as a degenerate number — ApplyAspectRatio bails out of the window resize on it, and the JSON
// export falls back to the simulation texture's own shape.
//
// Lives here, next to the enum it switches over, rather than in app.cpp where it started: it is a
// pure function of the enum with no window / GL / preview dependency, and both of its callers
// (app.cpp's window sizing and file_io.cpp's export) would otherwise have to reach across a layer
// to get at it. Keeping it single-source matters more than where it sits — a second hand-written
// ratio table is how the exported picture and the window it was framed in come to disagree.
inline float GetAspectRatio(AspectPreset preset) {
  switch (preset) {
    case AspectPreset::k16x9:
      return 16.0f / 9.0f;
    case AspectPreset::k3x2:
      return 3.0f / 2.0f;
    case AspectPreset::k4x3:
      return 4.0f / 3.0f;
    case AspectPreset::k1x1:
      return 1.0f;
    case AspectPreset::k2x1:
      return 2.0f;
    case AspectPreset::kFree:
    case AspectPreset::kMatchBg:
    default:
      return 0.0f;
  }
}

// Wavelength/weight pair for user-defined discrete spectra.
struct WlWeight {
  float wavelength = 550.0f;  // nm
  float weight = 1.0f;
  friend bool operator==(const WlWeight& a, const WlWeight& b) {
    return a.wavelength == b.wavelength && a.weight == b.weight;
  }
  friend bool operator!=(const WlWeight& a, const WlWeight& b) { return !(a == b); }
};

inline constexpr int kCustomSpectrumIndex = 6;
struct LightSpectrum {
  // Invariant: spectrum_index in [0, kSpectrumCount) selects a preset (custom_spectrum ignored);
  //            spectrum_index == kCustomSpectrumIndex means "use custom_spectrum" (custom_spectrum
  //            must be non-empty). Enforced at every write site (edit modal OK, file_io load).
  int spectrum_index = 2;  // Index into kSpectrumNames: 0=D50,1=D55,2=D65,3=D75,4=A,5=E, 6=Custom...
  std::vector<WlWeight> custom_spectrum;

  friend bool operator==(const LightSpectrum& a, const LightSpectrum& b) {
    return a.spectrum_index == b.spectrum_index &&
           (a.spectrum_index != kCustomSpectrumIndex || a.custom_spectrum == b.custom_spectrum);
  }
};

struct SunConfig : LightSpectrum {
  float altitude = 20.0f;
  float diameter = 0.5f;
  SunConfig() = default;
  SunConfig(float alt, float dia, int spectrum) : altitude(alt), diameter(dia) { spectrum_index = spectrum; }
  friend bool operator==(const SunConfig& a, const SunConfig& b) {
    return a.altitude == b.altitude && a.diameter == b.diameter &&
           static_cast<const LightSpectrum&>(a) == static_cast<const LightSpectrum&>(b);
  }
  friend bool operator!=(const SunConfig& a, const SunConfig& b) { return !(a == b); }
};

// Physical heights stay eye-relative; eye_height is project-only ground reference (meters).
struct LampConfig : LightSpectrum {
  float eye_height = 1.6f;
  float altitude = 12.0f;
  float distance = 20.0f;
  float radius = 0.15f;
  bool beam_enabled = false;
  bool aim_at_observer = false;  // Project intent; JSON exports the effective angles only.
  float beam_half_angle = 90.0f;
  float beam_tilt = 0.0f;
  float beam_azimuth = 0.0f;
  bool has_z_min = true;
  float z_min = -1.6f;
  bool has_z_max = false;
  float z_max = 28.4f;
  float range = 0.0f;
  float extinction_per_km = 1.0f;  // Fresh GUI documents; decoders retain their wire defaults.

  friend bool operator==(const LampConfig& a, const LampConfig& b) {
    return a.eye_height == b.eye_height && a.altitude == b.altitude && a.distance == b.distance &&
           a.radius == b.radius && a.beam_enabled == b.beam_enabled &&
           (!a.beam_enabled || (a.beam_half_angle == b.beam_half_angle && a.beam_tilt == b.beam_tilt &&
                                a.beam_azimuth == b.beam_azimuth)) &&
           a.has_z_min == b.has_z_min && (!a.has_z_min || a.z_min == b.z_min) && a.has_z_max == b.has_z_max &&
           (!a.has_z_max || a.z_max == b.z_max) && a.range == b.range && a.extinction_per_km == b.extinction_per_km &&
           static_cast<const LightSpectrum&>(a) == static_cast<const LightSpectrum&>(b);
  }
  friend bool operator!=(const LampConfig& a, const LampConfig& b) { return !(a == b); }
};

// Ground view is derived, never a second lamp position. Poles have exactly X=0.
struct LampGroundCoordinates {
  double distance, height, eye_height, lower_height, upper_height;
};
enum class LampCoordinate { kGroundDistance, kHeight, kEyeHeight, kAltitude, kEyeDistance, kLowerHeight, kUpperHeight };
LampGroundCoordinates ReadLampGroundCoordinates(const LampConfig& lamp);
void UpdateLampAim(LampConfig& lamp);
// Atomic finite edits; invalid/no-op input returns false. Eye moves preserve world lamp/layer positions,
// including disabled bounds. Altitude/distance edits keep the other authoritative coordinate fixed.
bool EditLampCoordinate(LampConfig& lamp, LampCoordinate coordinate, double value);

struct SimConfig {
  float ray_num_millions = 5.0f;
  int max_hits = 8;
  bool infinite = false;
  // scene.ray_allocation, held as a bool because the wire field is two-valued ("proportional" |
  // "adaptive") and the only editor is the Settings modal's Current value column (field-editor
  // registry `sim.ray_allocation`, a two-option combo) — there is no control on the main panel.
  // The string spelling lives only at the .lmc / JSON / C-API seams, via RayAllocationJsonName /
  // RayAllocationFromJsonName below. Were the field ever to grow a third value, this bool, the two
  // serializers in file_io.cpp, and the field-editor registration all change together (the combo
  // keeps that a one-line addition rather than a UI redesign).
  // The factory value here is the GUI DOCUMENT default — a new document, an .lmc saved before the
  // key existed, and a core JSON imported without it all land on it — and it is deliberately not
  // core's own default (proportional, which guards CLI regression batteries that never pass
  // through here): BuildScene always writes the key out explicitly, so core's default is never
  // consulted on a GUI-authored scene.
  bool ray_allocation_adaptive = true;

  friend bool operator==(const SimConfig& a, const SimConfig& b) {
    return a.ray_num_millions == b.ray_num_millions && a.max_hits == b.max_hits && a.infinite == b.infinite &&
           a.ray_allocation_adaptive == b.ray_allocation_adaptive;
  }
  friend bool operator!=(const SimConfig& a, const SimConfig& b) { return !(a == b); }
};

// scene.ray_allocation wire spellings for SimConfig::ray_allocation_adaptive, on BOTH the .lmc and
// the CLI-JSON path, mirroring core's vocabulary (doc/configuration.md), and reused by the Settings
// combo's option text (field_editor_registry.cpp) so the control and the serializers cannot drift
// apart. One codec pair for all three consumers. An unrecognised spelling reads as proportional —
// the same conservative side core itself falls to (with a warning) at commit; the GUI never writes
// one.
// Placement rule this pair follows (the other JSON-name tables in file_io.cpp, e.g.
// kDisplayModeJsonNames, deliberately stay file-local): a wire-name codec lives here, beside the
// field it serializes, once some field-editor widget needs its spelling too; one only file_io.cpp
// consumes stays a file_io.cpp static.
inline const char* RayAllocationJsonName(bool adaptive) {
  return adaptive ? "adaptive" : "proportional";
}
inline bool RayAllocationFromJsonName(const std::string& spelled) {
  return spelled == "adaptive";
}

// Lens type names (order must match Core's LensParam::LensType enum)
inline const char* const kLensTypeNames[] = {
  "Linear",
  "Fisheye Equal Area",
  "Fisheye Equidistant",
  "Fisheye Stereographic",
  "Dual Fisheye Equal Area",
  "Dual Fisheye Equidistant",
  "Dual Fisheye Stereographic",
  "Rectangular",
  "Fisheye Orthographic",
  "Dual Fisheye Orthographic",
  "Globe",
};
constexpr int kLensTypeCount = 11;
static_assert(sizeof(kLensTypeNames) / sizeof(*kLensTypeNames) == kLensTypeCount,
              "kLensTypeNames length must match kLensTypeCount");
static_assert(kLensTypeGlobe == kLensTypeCount - 1, "LensType enum terminal value must match kLensTypeCount - 1");

// Display order for the Lens Type combo. Decoupled from enum values so that
// orthographic variants group with their fisheye / dual-fisheye siblings
// without breaking shader and JSON serialization (which use the enum value
// directly as the wire index). The static_assert below pins the array length
// to kLensTypeCount so every new LensType is forced to declare a slot here.
// Note: the size assert does NOT check for duplicates — a value listed twice
// while another is omitted has the same length but silently hides the
// omitted lens from the combo. When adding/renaming entries, manually
// verify that every LensType appears here exactly once.
inline constexpr int kLensTypePresentationOrder[] = {
  kLensTypeLinear,
  kLensTypeFisheyeEqualArea,
  kLensTypeFisheyeEquidist,
  kLensTypeFisheyeStereographic,
  kLensTypeFisheyeOrthographic,
  kLensTypeDualFisheyeEqualArea,
  kLensTypeDualFisheyeEquidist,
  kLensTypeDualFisheyeStereographic,
  kLensTypeDualFisheyeOrthographic,
  kLensTypeRectangular,
  kLensTypeGlobe,
};
static_assert(sizeof(kLensTypePresentationOrder) / sizeof(*kLensTypePresentationOrder) == kLensTypeCount,
              "kLensTypePresentationOrder must list every LensType exactly once");

// Dual fisheye overlap: max |sky.z| for the overlap zone.
// = sin(5°) ≈ 0.0872. Each hemisphere extends 5° past the equator.
// This constant defines the GUI's internal texture format overlap. It is passed to core via
// BuildScene (file_io.hpp); core reads overlap from RenderConfig (no hardcoded value).
constexpr float kDualFisheyeOverlap = 0.0872f;

// Preset illuminant labels. The combo appends "Custom..." at kCustomSpectrumIndex; that entry is
// NOT part of kSpectrumNames because it is not a downstream illuminant enum — it flips SunConfig
// into the custom_spectrum path.
inline const char* const kSpectrumNames[] = { "D50", "D55", "D65", "D75", "A", "E" };
constexpr int kSpectrumCount = 6;  // number of preset illuminants (NOT the combo item count)
static_assert(kCustomSpectrumIndex == kSpectrumCount, "custom spectrum follows all presets");
constexpr int kSpectrumComboItemCount = 7;  // presets + "Custom..." tail
// Hard cap for GUI-side custom spectrum length. Mirrors LUMICE_MAX_CONFIG_SPECTRUM_ENTRIES / core
// wl_pool.hpp::kWlPoolSizeMax. Above kSpectrumSoftWarnCount the modal shows a "noisier per-wl
// sampling" advisory but does not block.
constexpr int kSpectrumHardMax = 255;
constexpr int kSpectrumSoftWarnCount = 64;  // mirrors core wl_pool.hpp::kWlPoolSizeDefault

inline const char* const kVisibleNames[] = { "Upper", "Lower", "Full" };
constexpr int kVisibleCount = 3;  // must stay in sync with fragment shader u_visible range (0-2)
static_assert(sizeof(kVisibleNames) / sizeof(*kVisibleNames) == kVisibleCount,
              "kVisibleNames length must match kVisibleCount");

// Display labels for RenderConfig::ev_mode, indexed by the same integer the core enum uses
// (0 = relative, 1 = absolute). A separate array from file_io.cpp's kEvModeJsonNames on purpose:
// that one is the wire format and must never move, this one is user-facing text and may. The same
// split already exists for kVisibleNames vs. the visible field's serialized integer.
inline const char* const kEvModeNames[] = { "Relative", "Absolute" };
constexpr int kEvModeCount = 2;
static_assert(sizeof(kEvModeNames) / sizeof(*kEvModeNames) == kEvModeCount,
              "kEvModeNames length must match kEvModeCount");

// Display labels for the tone (tone-reproduction operator) combo, mirroring core
// RenderConfig::Tone. Same split as kEvModeNames above: these are what the user reads, the
// serialized spelling is the lowercase pair in file_io.cpp's kToneJsonNames.
inline const char* const kToneNames[] = { "Screen", "Print" };
constexpr int kToneCount = 2;
static_assert(sizeof(kToneNames) / sizeof(*kToneNames) == kToneCount, "kToneNames length must match kToneCount");

// Display labels for the display-mode combo, mirroring core RenderConfig::DisplayMode. Same split
// as kToneNames: user-facing text here, the serialized spelling in file_io.cpp's
// kDisplayModeJsonNames. A plain hyphen, not U+2212: the label must render in the embedded font.
inline const char* const kDisplayModeNames[] = { "Normal", "Channel B-R" };
constexpr int kDisplayModeCount = 2;
static_assert(sizeof(kDisplayModeNames) / sizeof(*kDisplayModeNames) == kDisplayModeCount,
              "kDisplayModeNames length must match kDisplayModeCount");

inline const int kSimResolutions[] = { 512, 1024, 2048, 4096 };
constexpr int kSimResolutionCount = 4;
// The same four values as the combo shows them. Written once here rather than at each control:
// the View panel's combo and the defaults panel's registered editor both offer this field, and a
// second hand-typed label array is how the two come to disagree about what "1024" selects.
inline const char* const kSimResolutionLabels[] = { "512", "1024", "2048", "4096" };
static_assert(sizeof(kSimResolutionLabels) / sizeof(*kSimResolutionLabels) == kSimResolutionCount,
              "kSimResolutionLabels must cover kSimResolutions");

struct RenderConfig {
  int lens_type = 0;  // Index into kLensTypeNames
  float fov = 90.0f;
  float elevation = 0.0f;
  float azimuth = 0.0f;
  float roll = 0.0f;
  int sim_resolution_index = 1;  // Index into kSimResolutions (default 1024)
  int visible = 2;               // Index into kVisibleNames (0=upper, 1=lower, 2=full)
  bool front = false;            // Independent front-hemisphere clip flag (AND with base)
  float background[3] = { 0.0f, 0.0f, 0.0f };
  // The paper colour under `tone == 1` (print). sRGB here, like `background` beside it and unlike
  // core's linear RenderConfig::paper_ — file_io.cpp's export arm converts.
  //
  // WHITE by default, the opposite of `background`, and that opposition is the whole reason it is a
  // second field rather than a reuse of `background`: under the subtractive operator a black ground
  // renders an all-black page, so reusing `background` would put that state one tick-box away. See
  // doc/rendering/print-mode-subtractive-ink.md decision D5.
  float paper[3] = { 1.0f, 1.0f, 1.0f };
  // Serialized only (file_io.cpp) — no editor registers it (field_editor_registry.cpp), so
  // nothing in the running GUI can change it. See the RenderConfigResimFields comment below.
  float ray_color[3] = { 1.0f, 1.0f, 1.0f };
  float exposure_offset = 0.0f;  // EV: intensity_factor = 2^exposure_offset
  // Which anchor the SERVER measures its exposure scale against, mirroring core
  // RenderConfig::EvMode (0 = relative / P99 self-anchor, 1 = absolute / emitted energy).
  // 0 matches core's default, so a document that never mentions it renders the way the GUI
  // preview always has.
  //
  // Held as a plain int and registered in field_editor_registry.cpp as "renderer.ev_mode", which
  // is what puts it in the Display group's Mode combo and in the defaults panel's field table at
  // the same time. Deliberately NOT a member of RenderConfigResimFields below: switching modes
  // only changes which anchor the client-side conversion divides by, never the simulation output
  // — see the static_assert note further down for the full argument.
  int ev_mode = 0;
  // Which tone-reproduction operator turns the accumulated radiance into pixels, mirroring core
  // RenderConfig::Tone (0 = screen / additive, 1 = print / subtractive). 0 matches core's default,
  // so a document that never mentions it renders the way the preview always has.
  //
  // Held as a plain int and registered as "renderer.tone", exactly like `ev_mode` above, and
  // excluded from RenderConfigResimFields for the same reason — see the static_assert note further
  // down. Read through IsPrintTone() below rather than compared inline; the operator itself now
  // lives in the preview shader and in the CLI's PostSnapshot, and the fields it takes the colour
  // channel over from are listed at doc/rendering/print-mode-subtractive-ink.md §7.
  int tone = 0;
  // Globe lens only: how far behind the sphere's silhouette its far side stays visible, fading
  // like fog (lm_proj::GlobeBackFadeWeight on the core side; the shader's globeBackFadeWeight
  // here). Same units and meaning as core's RenderConfig::globe_back_fade_; 0 — the default — is
  // the camera-facing hemisphere only. A T-view field: excluded from RenderConfigResimFields below
  // like lens_type / fov, because the simulation renders a fixed full-sky texture and the far side
  // is just a second sample of it at display time.
  float globe_back_fade = 0.0f;
  // What the finished picture is shown as, mirroring core RenderConfig::DisplayMode (0 = normal,
  // 1 = the channel-B-R diagnostic). A post-process the preview shader applies to the pixels the
  // screen operator produced; inert under print. Registered as "renderer.display_mode" and excluded
  // from RenderConfigResimFields and from the Revert baseline for exactly tone's reason: it is a
  // display-time reading of already-simulated data. Read through IsChannelBrDisplay() below.
  int display_mode = 0;

  bool operator==(const RenderConfig& o) const {
    return lens_type == o.lens_type && fov == o.fov && elevation == o.elevation && azimuth == o.azimuth &&
           roll == o.roll && sim_resolution_index == o.sim_resolution_index && visible == o.visible &&
           front == o.front && std::equal(background, background + 3, o.background) &&
           std::equal(paper, paper + 3, o.paper) && std::equal(ray_color, ray_color + 3, o.ray_color) &&
           exposure_offset == o.exposure_offset && ev_mode == o.ev_mode && tone == o.tone &&
           globe_back_fade == o.globe_back_fade && display_mode == o.display_mode;
  }
  bool operator!=(const RenderConfig& o) const { return !(*this == o); }
};

// Is this renderer under the subtractive (print) operator?
//
// The ONE place the GUI spells this comparison. doc/rendering/print-mode-subtractive-ink.md §7's rule — print
// takes over the colour channel, so every field that carries information in a hue is mutually
// exclusive with it — has four instances and therefore at least six call sites; six hand-written
// `tone == 1` are six chances to write `!=` and one place for a future third tone to be missed.
//
// It compares against kDocumentTonePrint rather than core's RenderConfig::kPrint enumerator, and
// that is not a preference: src/gui/ reaches core only through the C API (AGENTS.md's public-API
// boundary, enforced by scripts/check_policies.py), so the enumerator is not visible here and
// kDocumentTonePrint is its published spelling. `tone` is held as a plain int for the same reason.
inline bool IsPrintTone(const RenderConfig& renderer) {
  return renderer.tone == kDocumentTonePrint;
}

// Is the channel-B-R diagnostic on SCREEN? The one place the GUI spells this, for IsPrintTone's
// reason. "On screen", not merely "selected": under print the field is kept but inert (print never
// computes R and B separately), so every exclusion this mode imposes — the background photo, the
// raypath-colour composite — is lifted again while print is on, exactly as the picture says.
inline bool IsChannelBrDisplay(const RenderConfig& renderer) {
  return renderer.display_mode == kDocumentChannelBr && !IsPrintTone(renderer);
}

// Is the background photo in the frame this renderer draws? The pure half of BgPhotoOnScreen
// (app.hpp), which supplies `has_background` from the live renderer; split out so a caller asking
// about a renderer OTHER than the document's — the Screenshot export in the other display mode —
// reads the same rule instead of restating it.
inline bool BgPhotoInFrame(bool has_background, bool bg_show, const RenderConfig& renderer) {
  return has_background && bg_show && !IsPrintTone(renderer) && !IsChannelBrDisplay(renderer);
}

// Has this renderer's ground run out of room for the picture to show against?
//
// doc/rendering/print-mode-subtractive-ink.md §8 (owner decision D6): the two tone operators have one
// degenerate direction each — a white sky under screen, a black paper under print — and they are ONE
// idea, so they are ONE predicate. That predicate is util/contrast_headroom.hpp's, which the CLI
// calls too (src/server/server.cpp's WarnLowContrastHeadroom); these two functions exist only to
// hand it the right field and the right direction.
//
// They forward and do nothing else — no extra condition, no GUI-only exception, no second
// comparison against the threshold. That restriction is the point of having them: a branch added
// here would make the GUI a second authority on when the warning fires, and then "the threshold is
// defined in one place" would be true of the constant while being false of the judgement.
//
// No conversion, unlike the CLI's caller: RenderConfig::background / ::paper here are sRGB already
// (see their declarations above), which is the domain the predicate is defined on.
inline float ContrastHeadroomMarginFor(const RenderConfig& renderer) {
  const bool print = IsPrintTone(renderer);
  return ContrastHeadroomMargin(print ? renderer.paper : renderer.background,
                                print ? ToneLawLimit::kBlack : ToneLawLimit::kWhite);
}

inline bool ContrastHeadroomIsLowFor(const RenderConfig& renderer) {
  const bool print = IsPrintTone(renderer);
  return ContrastHeadroomIsLow(print ? renderer.paper : renderer.background,
                               print ? ToneLawLimit::kBlack : ToneLawLimit::kWhite);
}

// The one-click fix offered beside that warning, as a function rather than as a lambda inside the
// button: what it changes is the part worth asserting, and asserting it through a real click would
// need a window and an ImGuiTestContext for a two-line mutation.
//
// The two arms are deliberately NOT symmetric, and each one is the smallest move that restores a
// visible picture:
//   screen, near-white sky  -> switch to print. The sky the user picked is kept, because a pale sky
//                              is a perfectly good PAPER; it is the additive law that cannot use it.
//   print, near-black paper -> reset the paper to its default white, and STAY in print. The user is
//                              fixing print's ground, not asking to leave print, and switching tone
//                              back would undo the choice they just made.
// The default is read off a default-constructed RenderConfig rather than written as {1,1,1}, the same
// way server.cpp's notices read theirs, so a change to the field's default needs no edit here.
inline void ApplyHeadroomFix(RenderConfig& renderer) {
  if (IsPrintTone(renderer)) {
    const RenderConfig kDefaults{};
    std::copy(kDefaults.paper, kDefaults.paper + 3, renderer.paper);
  } else {
    renderer.tone = kDocumentTonePrint;
  }
}

// The resim-eligible projection of RenderConfig: ONLY the fields whose change genuinely requires
// re-running / rebuilding the simulation. Everything else is client-side display state.
//
// This type is the single place that field list is written down. Three questions read it, and all
// three are its own members so they cannot drift apart:
//   From(live)      — capture the projection (what a commit records).
//   Matches(live)   — has the live config changed in a resim-relevant way? (the "is it dirty"
//                     predicate: gui_state_reconcile.cpp::DiffAgainstCommitBaseline and
//                     app.cpp::DoRun's expect_rebuild).
//   ApplyTo(live)   — restore the projection (what Revert puts back).
// Capture and restore covering exactly the compared field set is the point, not a coincidence:
// a Revert baseline wider than the predicate would discard edits the UI never counted as changes
// (a view drag never lights the Revert button, so Revert must not undo it).
//
// EXCLUDED — T-view fields (doc/gui/gui-state-governance.md §2 row "T-view"): the simulation always
// renders a fixed full-sky dual-fisheye and the GUI reprojects it in the preview GL shader, so
// these are pure client-side reprojection / crop parameters uploaded as shader uniforms
// (preview_renderer.cpp: u_lens_type / u_visible / u_front) and never travel to the server:
//   lens_type, fov, elevation, azimuth, roll  — camera view angle + projection (mouse orbit /
//                                                lens combo). Including them made every drag /
//                                                lens switch falsely trigger a re-sim (auto-restart
//                                                in infinite-rays mode; "Configuration changed" in
//                                                finite mode). That was the view-dirty regression:
//                                                only exposure_offset had been carved out.
//   visible, front                            — upper/lower/full hemisphere clip (display crop).
//   globe_back_fade                           — the globe lens's far-side fade: a second sample of
//                                                the same full-sky texture (u_globe_back_fade).
//   exposure_offset                           — EV (doc/rendering/ev-pipeline-architecture.md §6.4/§6.5;
//                                                pushed every frame via LUMICE_SetCompositeExposure).
//
//   background                                — the colour shown behind the rays. Unlike every other
//                                                name above it is NOT structurally absent from the
//                                                Revert baseline: it keeps its own slot,
//                                                ConfigSnapshot::renderer_background, so an edit is
//                                                undoable without ever counting as a change. That is
//                                                the "not dirty / not epoch" half of T-display in
//                                                doc/gui/gui-state-governance.md §2; the other half (a
//                                                display-time push to the server) does not exist yet,
//                                                so a background edit currently reaches nothing until
//                                                the next commit. Do not read this entry as "the push
//                                                path is built".
//
//   ray_color                                 — carries no live control at all: no row in
//                                                field_editor_registry.cpp, so nothing the running
//                                                GUI does can ever change it. A loaded document's
//                                                value round-trips through Revert/Save unedited and
//                                                can therefore never produce a resim-eligible diff.
//                                                Formerly INCLUDED here specifically to keep an
//                                                edit reaching Run — that reasoning is gone along
//                                                with the control it existed for. Still serialized
//                                                (file_io.cpp) so a document saved before the
//                                                control's removal keeps round-tripping its stored
//                                                value byte-for-byte. BuildScene hard-codes the
//                                                "use the material's own spectral colour" sentinel
//                                                and never reads it either way, unrelated to this
//                                                projection's field list.
//
// INCLUDED — sim_resolution_index: changes the sim render grid → genuine re-sim. Two other members
// this list used to carry are gone: opacity had no drawing consumer anywhere in the tree, and
// ray_color lost its only reason for inclusion above. Both were removed rather than left here
// describing a resim that changes nothing.
//
// Consumers: gui_state_reconcile.cpp::DiffAgainstCommitBaseline, app.cpp::DoRun expect_rebuild,
// and GuiState::ConfigSnapshot's Revert baseline (single source of truth — do not fork).
struct RenderConfigResimFields {
  int sim_resolution_index;

  static RenderConfigResimFields From(const RenderConfig& r) { return { r.sim_resolution_index }; }

  // Write back onto a live RenderConfig, touching nothing outside this projection.
  void ApplyTo(RenderConfig& r) const { r.sim_resolution_index = sim_resolution_index; }

  // Does `live` still agree with this captured baseline on the resim-eligible fields?
  bool Matches(const RenderConfig& live) const { return From(live) == *this; }

  // Value-type equality, kept as free friends so two captured projections can be compared
  // directly (tests and debugging do this); `Matches` above is the live-vs-baseline shorthand
  // built on top of it, not the only intended consumer.
  friend bool operator==(const RenderConfigResimFields& a, const RenderConfigResimFields& b) {
    return a.sim_resolution_index == b.sim_resolution_index;
  }
  friend bool operator!=(const RenderConfigResimFields& a, const RenderConfigResimFields& b) { return !(a == b); }
};

// The field-set guards for the two structs above. Deliberately OUTSIDE the platform gate that
// follows: a member COUNT is the same on every target, so gating it would buy nothing and would
// leave Linux/Windows without the half of the check that works there. The sizeof pins below stay
// gated because a byte size is not portable.
//
// WHEN ONE FIRES the compiler says "decomposes into N elements, but M names were provided". A
// field was added to or removed from that struct, and the dispositions spelled out under the
// platform gate below are what has to be decided.
//
// Anonymous-namespace, not inline: unlike the shared RenderConfig (core) guard in
// render_config.hpp, these two have no second consumer translation unit, so an internal-linkage
// copy per including TU is the right shape — no reason to give a never-called probe external
// linkage.
namespace {
[[maybe_unused]] void RenderConfigFieldSetGuard(const RenderConfig& c) {
  [[maybe_unused]] const auto& [lens_type, fov, elevation, azimuth, roll, sim_resolution_index, visible, front,
                                background, paper, ray_color, exposure_offset, ev_mode, tone, globe_back_fade,
                                display_mode] = c;
}
[[maybe_unused]] void RenderConfigResimFieldsGuard(const RenderConfigResimFields& r) {
  [[maybe_unused]] const auto& [sim_resolution_index] = r;
}
}  // namespace

// Apple Silicon + libc++ only. Layout pins, mirroring the EntryCard pattern (see below).
// Linux/Windows CI still compiles both structs; this only pins the Apple main-dev platform.
#if defined(__APPLE__) && defined(__aarch64__)
// RenderConfig: this SIZE tripwire is not what turns "a field was added/removed" into a compile
// error — that guarantee belongs to RenderConfigFieldSetGuard above, which counts member
// declarations and fires unconditionally on every platform, not just this Apple-gated one.
// Pinning the SIZE here does not by itself catch that case: sizeof is blind to a field that lands
// in an alignment hole, the same failure mode measured on the two structs above (add a bool
// somewhere padding-friendly and this assert stays silent). What this assert alone still catches,
// that the guard does not, is a change WITHIN a field — a nested struct gaining a member, a type
// widening — which moves the byte size without moving the member count.
//
// WHICH ONE fired says what is being decided, and the two are not the same question. The GUARD
// firing means a field was added or removed, and that field has to be placed in one of three
// dispositions: it belongs in RenderConfigResimFields above (participates in resim eligibility);
// it is excluded outright, captured by nothing (like exposure_offset and the T-view fields); or it
// is excluded from resim eligibility but still Revert-tracked through its own ConfigSnapshot slot
// (like background — see ConfigSnapshot::renderer_background). This SIZE assert firing ALONE
// means no field was added or removed — some existing field grew — so there is no new name to
// place; what has to be re-checked is whether the grown field's new content changes the
// disposition already recorded for it.
//
// ev_mode (v4.16) is EXCLUDED, and it now HAS a control (the Display group's Mode combo, plus the
// defaults panel's registered editor) — so the exclusion is a decision, not the absence of one.
// The reason is the same one that excludes exposure_offset a few lines up: switching the mode
// changes which anchor the GUI divides by when it converts the already-simulated XYZ to pixels
// (mono_exposure_scale.hpp), and that conversion happens client-side every frame. The simulation
// output itself is identical under both modes. So a mode switch must NOT flip a finished run into
// kModified, and Revert must not put the old mode back as if it were a config edit awaiting a
// re-run — it is a display-time reading of the same data, exactly like EV.
//
// The composite path is the one place where the mode does reach the server (RenderConsumer picks
// its anchor from config_.ev_mode_ at CommitConfig time), and there it deliberately takes effect
// on the next Run rather than the next frame — see the note at component_compositor.cpp's
// CompositeAnchorScale. That is a slower path to the same value, not a resim dependency.
//
// tone and paper (v4.27) take the two dispositions ev_mode and background already hold, one each,
// and the split is not arbitrary: `tone` is a display-mode SWITCH and `paper` is a COLOUR, which
// is exactly the line those two precedents already fall on. `tone` is excluded outright, like
// ev_mode — picking an operator is a display-time reading of already-simulated data, so it must
// not flip a finished run into kModified and Revert must not put the old mode back as if it were a
// config edit awaiting a re-run. `paper` is excluded from resim but Revert-tracked through its own
// ConfigSnapshot slot, like background — editing a colour must not re-run anything, but Revert
// must still put the previous one back.
// globe_back_fade is excluded outright, with lens_type / fov and the other T-view fields: it
// changes where the preview samples an already-simulated texture, never the simulation, and it has
// no "undo me" claim of the background / paper kind — a lens-view slider, not a colour.
// display_mode (84 -> 88) is EXCLUDED outright, captured by nothing, for tone's reason: it picks
// how already-simulated data is shown, so it must neither dirty a finished run nor be put back by
// Revert.
static_assert(sizeof(RenderConfig) == 88, "RenderConfig layout changed — see RenderConfigFieldSetGuard above");
// RenderConfigResimFields: naming the field list once does NOT by itself keep the three
// directions in step. From() aggregate-initializes, so a newly added field is silently
// value-initialized rather than rejected, and ApplyTo()/operator== would quietly keep working on
// the old subset.
//
// Pinning the SIZE does not turn that omission into a compile error either, which is what this
// comment used to claim. sizeof is blind to a field that lands in an alignment hole — measured
// on the two structs above, and this one is one member away from having such a hole itself (add
// an int and a bool and the next bool is free). RenderConfigResimFieldsGuard above is what makes
// "a field was added or removed" a compile error, because it counts member declarations.
//
// What NOTHING here guarantees is the three-way part: once the guard has told you a field
// appeared, keeping From / ApplyTo / operator== consistent about it is a code-review duty, not a
// compile-time one. A stronger mechanism (a user-declared constructor to force From to name every
// field) is deliberately not built: this struct holds one field and no drift has ever escaped
// here, so the cost is not carried by any observed harm.
static_assert(sizeof(RenderConfigResimFields) == 4,
              "RenderConfigResimFields layout changed — re-check From/ApplyTo/operator== together");
#endif

// Resettable subset of RenderConfig (the View `Reset` button targets these
// four fields). Adding a resettable field here requires adding the matching
// field to RenderConfig and updating every DefaultViewParamsFor branch.
struct ViewDefaults {
  float fov;
  float elevation;
  float azimuth;
  float roll;
};

// Default view parameters per lens type, used by the View `Reset` button.
// Uses explicit lens-type sets (kFov180LensTypes / explicit orthographic /
// kLensTypeGlobe) instead of range comparisons, so adding a new LensType
// fails the kFov180LensTypeCount static_assert rather than silently picking
// a default.
inline ViewDefaults DefaultViewParamsFor(int lens_type) {
  float fov = 90.0f;  // linear / rectangular / orthographic family / fallback
  float azimuth = 0.0f;
  if (LensIsFov180(lens_type)) {
    fov = 180.0f;
  } else if (lens_type == kLensTypeGlobe) {
    fov = 30.0f;
    // Globe is outside-in: az=0 puts the camera behind the sphere. Default az=-180
    // so View Reset shows the same forward direction as non-Globe lenses at az=0.
    // Lens-combo direction continuity is handled separately by the transform formula
    // in RenderRightPanel (app_panels.cpp), not by this default.
    azimuth = -180.0f;
  }
  // Orthographic single + dual already fall through to 90; no extra branch.
  return { fov, 0.0f, azimuth, 0.0f };
}

// Low-level pose transform used when a lens type actually changes. This does not model the user
// action or any session state; `SelectLensType` in view_look_at.cpp is the GUI action owner.
//
// Deliberately NOT applied by .lmc loading or by tests that write lens_type directly: those carry
// their own fov/pose and must keep them.
inline void TransformViewForLensSelection(RenderConfig& r, int new_lens_type) {
  if (r.lens_type == new_lens_type) {
    return;
  }
  const bool was_globe = (r.lens_type == kLensTypeGlobe);
  const bool now_globe = (new_lens_type == kLensTypeGlobe);
  r.lens_type = new_lens_type;
  // Reset fov to the new lens' default so e.g. first-time entry to Globe uses 30° instead of
  // inheriting Linear's 90°.
  r.fov = DefaultViewParamsFor(new_lens_type).fov;
  if (was_globe != now_globe) {
    // Globe is outside-in: crossing the boundary inverts both az and el.
    // az: add 180 (mod 360) — self-inverse, same formula both directions.
    r.azimuth += 180.0f;
    if (r.azimuth > 180.0f) {
      r.azimuth -= 360.0f;
    }
    // el: negate — self-inverse, same formula both directions.
    r.elevation = -r.elevation;
    // Globe el is limited to ±89° to avoid view-matrix degeneracy.
    if (now_globe) {
      r.elevation = std::max(-89.0f, std::min(89.0f, r.elevation));
    }
  }
}

// Globe lens forces roll=0 at render time without writing back to the stored
// RenderConfig.roll (so switching back to a non-Globe lens preserves the
// user's prior roll value). Apply this helper at every ViewParam.roll fill
// site that feeds BuildViewMatrix or overlay label projection.
inline float EffectiveRollForLens(int lens_type, float stored_roll) {
  return (lens_type == kLensTypeGlobe) ? 0.0f : stored_roll;
}

// The front-hemisphere clip as the picture actually applies it under `lens_type`. Stored and
// effective values are two concepts, exactly as for roll above: RenderConfig.front holds the
// user's choice, and under a lens the clip does not apply to it stays untouched — the control is
// greyed there, so the stored value cannot change and IS the memory of the last choice made under
// a lens that does take it. Switching back restores it with no extra state.
//
// Every reader that asks "is the picture clipped to the front hemisphere?" goes through here — the
// preview's ViewProjection, the annotation anchors' view input, the exported config (kJsonExport)
// and the checkbox's displayed tick. The lens set is the one the front control's gate
// (field_editor_registry.cpp's WhenFrontClipApplies) greys the control under, built from the
// same two primitives (LensIsFullSky / kLensTypeGlobe); test_field_editor_chain.cpp pins the
// two to agree per lens.
//
// Wider than EffectiveRollForLens on purpose: roll is inert in the full-sky lenses' shader paths
// anyway, so only Globe needs forcing; the front clip is NOT inert there — the preview shader's
// u_front test runs under every lens — so every lens outside the control's domain must see false.
inline bool EffectiveFrontForLens(int lens_type, bool stored_front) {
  return (LensIsFullSky(lens_type) || lens_type == kLensTypeGlobe) ? false : stored_front;
}

// Raypath color (predicate-based color design): GUI-side raypath color model.
// Mirrors LUMICE_ColorClassRef / LUMICE_ColorClass but with GUI-friendly types
// (crystal pool ids instead of LUMICE C-API ids, predicate text instead of a
// filled LUMICE_ColorPredicate). Full design in
// doc/gui/gui-custom-spectrum-and-raypath-color.md §4.0.
struct ColorClassRefConfig {
  int layer_idx = 0;           // scattering layer index
  int crystal_pool_id = 0;     // index into GuiState::crystals (NOT the LUMICE C-API id)
  bool match_all = true;       // true → LUMICE_FILTER_TYPE_UNSET (whole crystal); false → parse predicate_text
  std::string predicate_text;  // parsed via raypath_segments.hpp; must yield exactly one Factor
  // Per-reference symmetry — per-ref P/B/D symmetry bitmask. Defaults are all false (kSymNone) to
  // mirror core RaypathColorRef::symmetry_ (literal single-orientation match); this
  // deliberately diverges from FilterConfig's default-all-true — see
  // src/config/raypath_color_config.hpp:32 for the design rationale.
  bool sym_p = false;
  bool sym_b = false;
  bool sym_d = false;

  uint32_t population = 0;  // Exclusive: stable entry identity instead of layer + crystal.
  uint32_t term = 0;

  friend bool operator==(const ColorClassRefConfig& a, const ColorClassRefConfig& b) {
    return a.population == b.population && a.term == b.term && a.layer_idx == b.layer_idx &&
           a.crystal_pool_id == b.crystal_pool_id && a.match_all == b.match_all &&
           a.predicate_text == b.predicate_text && a.sym_p == b.sym_p && a.sym_b == b.sym_b && a.sym_d == b.sym_d;
  }
  friend bool operator!=(const ColorClassRefConfig& a, const ColorClassRefConfig& b) { return !(a == b); }
};

// State governance — ColorClassConfig split into structural vs display sub-structs so
// the reconciler can route them onto separate channels (doc/gui/gui-state-governance.md §4 支柱 1).
// Public inheritance chosen over nested named members: keeps every existing `cls.combine` /
// `cls.color` / `cls.z_order` etc. field-access site working unchanged (base-class member lookup),
// while giving the type system the "a function signature that receives `const ColorClassStructState&`
// structurally cannot see display fields" guarantee (plan §3 D1). No aggregate initialisation
// use, no sizeof-static_assert on this type — verified by grep before choosing inheritance.
struct ColorClassStructState {
  // Any (0), All (1), or DNF (2): AND within each nonzero term, OR across terms.
  int combine = kDocumentCombineAny;
  bool IsDnf() const { return combine == kDocumentCombineDnf; }
  std::vector<ColorClassRefConfig> match;
  uint32_t created = 0;
  uint32_t population = 0;  // Nonzero for whole-population paint, never a custom condition.

  friend bool operator==(const ColorClassStructState& a, const ColorClassStructState& b) {
    return a.created == b.created && a.population == b.population && a.combine == b.combine && a.match == b.match;
  }
  friend bool operator!=(const ColorClassStructState& a, const ColorClassStructState& b) { return !(a == b); }
};

struct ColorClassDisplayState {
  float color[3] = { 1.0f, 1.0f, 1.0f };
  bool visible = true;  // A4 footgun: LUMICE_ColorClass zero-init has visible=0 (hidden). GUI new-class must be true.
  bool solo = false;
  int z_order = 0;  // display-only; never used as vector index (lane-binding z-order/lane-binding decoupling).

  friend bool operator==(const ColorClassDisplayState& a, const ColorClassDisplayState& b) {
    return std::equal(std::begin(a.color), std::end(a.color), std::begin(b.color)) && a.visible == b.visible &&
           a.solo == b.solo && a.z_order == b.z_order;
  }
  friend bool operator!=(const ColorClassDisplayState& a, const ColorClassDisplayState& b) { return !(a == b); }
};

struct ColorClassConfig : ColorClassStructState, ColorClassDisplayState {
  // Note: label / summary is rebuilt on the fly from `match` at render time,
  // no cache field kept (plan-review Minor #1; a05 减法优先).

  friend bool operator==(const ColorClassConfig& a, const ColorClassConfig& b) {
    return static_cast<const ColorClassStructState&>(a) == static_cast<const ColorClassStructState&>(b) &&
           static_cast<const ColorClassDisplayState&>(a) == static_cast<const ColorClassDisplayState&>(b);
  }
  friend bool operator!=(const ColorClassConfig& a, const ColorClassConfig& b) { return !(a == b); }
};

// MS layer prob helpers (single source of truth for both panels.cpp last-layer
// four-state UI and app_panels.cpp "+ Layer" continuation-prob promotion).
// Keep these in one place: if the two sites diverge, a slider-dragged near-zero
// (e.g. 1e-7) can pass the strict != 0.0f check in one site while the epsilon
// check locks/unlocks in the other, silently defeating footgun #2's guard.
// kProbZeroEps = half the SliderWithInput "%.2f" step (0.01), so any value that
// the UI displays as "0.00" is treated as zero.
// Accepted GUI/CLI asymmetry (code-review Minor-2): the CLI last-layer warning
// uses a strict `prob > 0` (hand-written JSON has no slider drift), so a value
// in (0, kProbZeroEps) — e.g. a hand-edited last-layer 0.001 — warns on the CLI
// but reads as "zero" (disabled, no icon) in the GUI. This is intentional and
// harmless: such a value is below the panel's display precision and discards
// < 0.5% of output rays; forcing the GUI to flag it would contradict the
// display-precision rationale of kProbZeroEps.
constexpr float kProbZeroEps = 0.005f;
constexpr float kDefaultContinuationProb = 0.8f;
inline bool IsProbZero(float p) {
  return p < kProbZeroEps;
}

// kProportionZeroEps is the entry-weight counterpart of kProbZeroEps above, and
// is derived the same way: half the SliderWithInput "%.1f" step (0.1) used by
// the entry card's Weight slider (panels.cpp), so any weight the UI displays as
// "0.0" is treated as zero.
constexpr float kProportionZeroEps = 0.05f;
inline bool IsProportionZero(float p) {
  return p < kProportionZeroEps;
}

// True when the layer has entries but not one of them contributes a non-zero
// weight to the run, i.e. the layer produces no rays. Kept as a free function
// (same pattern as IsProbZero above) so the panel's warning predicate is
// testable without an ImGui context: the warning itself is drawn with
// TextColored, which IsItemHovered/ItemExists cannot reach from a gui_test.
//
// The predicate is built on the quantity that actually reaches the engine, not
// on `enabled`: BuildScene emits `enabled ? proportion : 0` for every entry
// (file_io.cpp), so "every crystal excluded" and "every weight at zero" are the
// same core config byte for byte. A predicate reading only `enabled` gave the
// user two different answers about one engine state, which is why there is one
// predicate here rather than two.
//
// Per-entry rather than a layer-wide sum: `proportion` is non-negative over the
// whole GUI-reachable domain (the Weight slider clamps to [0, 100]), and for
// non-negative terms "the sum is zero" and "every term is zero" are the same
// proposition. The two forms only diverge for a negative weight, which no
// control can produce and only a hand-edited JSON can carry — an existing gap in
// the load path, deliberately not addressed here.
//
// An empty layer is deliberately NOT "produces no rays" — it has no crystals in
// it, so a message about what the user turned off would be about something they
// never did.
inline bool LayerProducesNoRays(const Layer& layer) {
  return !layer.entries.empty() && std::all_of(layer.entries.begin(), layer.entries.end(), [](const EntryCard& e) {
    return !e.enabled || IsProportionZero(e.proportion);
  });
}

// ---- Sky reference-point markers ----
//
// One named direction's appearance in the GUI. WHAT the direction is lives in core's
// LUMICE_ANNOTATION_MARKER_* id space, not here; this struct only carries what the GUI decides
// about it, which is exactly the three questions the panel's row asks: draw the ring, draw the
// name, and in what colour.
//
// Radius and opacity are absent for the same reason they are absent from LUMICE_MarkerStyle: they
// are family-wide (GuiState::markers_alpha / markers_radius_px), because the family is read as a
// family and colour is what tells its members apart.
struct MarkerAppearance {
  bool show = false;
  bool label = false;
  float color[3] = { 0.8f, 0.2f, 0.2f };
};

// The six factory appearances, in core-id order. A function rather than a brace initializer on the
// field itself because the GuiState field-tier gate (scripts/check_policies.py) reads ONE LINE per
// field, and a six-element aggregate initializer cannot be one line — `= MakeDefaultMarkers()` can,
// and the gate documents that call-style form as supported. The colours are chosen to be
// distinguishable from one another in a single frame, which is what the family's whole design rests
// on: telling the points apart is what colour is for here (LUMICE_MarkerStyle says the same).
inline std::array<MarkerAppearance, kDocumentMarkerCount> MakeDefaultMarkers() {
  return { {
      { false, false, { 0.85f, 0.25f, 0.25f } },  // Zenith    — the red the zenith/nadir pair had
      { false, false, { 0.35f, 0.55f, 1.00f } },  // Nadir     — blue, the zenith's opposite
      { false, false, { 1.00f, 0.85f, 0.20f } },  // Sun       — yellow
      { false, false, { 0.55f, 0.85f, 1.00f } },  // Subsun    — pale cyan, the sun's reflection
      { false, false, { 1.00f, 0.55f, 0.15f } },  // Anthelion — orange
      { false, false, { 0.65f, 0.40f, 0.95f } },  // Antisolar — violet
  } };
}

// The two name tables, both INDEXED BY THE CORE ID and pinned to it by the static_asserts below.
// Two rather than one because the two audiences are different and must be allowed to diverge: the
// display name is a user-facing string a translator or a designer may change at any time, the
// serial name is part of the .lmc key path and changing it silently orphans every saved document.
inline constexpr const char* kMarkerDisplayNames[kDocumentMarkerCount] = {
  "Zenith", "Nadir", "Sun", "Subsun", "Anthelion", "Antisolar",
};
inline constexpr const char* kMarkerSerialNames[kDocumentMarkerCount] = {
  "zenith", "nadir", "sun", "subsun", "anthelion", "antisolar",
};
static_assert(sizeof(kMarkerDisplayNames) / sizeof(kMarkerDisplayNames[0]) == kDocumentMarkerCount,
              "one display name per marker id");
static_assert(sizeof(kMarkerSerialNames) / sizeof(kMarkerSerialNames[0]) == kDocumentMarkerCount,
              "one serial name per marker id");

// Which of a marker row's three serialized leaves a key names.
enum class MarkerKeyPart { kLine, kLabel, kColor };

// The two families of iso-angular rings the Angular Distance section edits: about the sun
// (GuiState::sun_circle_angles) and about the optical axis (GuiState::view_dist_angles).
enum class AngularDistFamily { kSun, kView };

// THE one place a per-marker serialization key is spelled. Every consumer — the writer and the
// reader in file_io.cpp, the editor registry, the tests — calls this rather than writing
// "overlay_marker_sun_color" out by hand, so a rename is one edit and the four sides cannot drift.
// Not a constexpr table of 18 strings because the shape (family, name, part) is the thing worth
// stating; a table would be the same 18 literals with the rule left implicit.
inline std::string MarkerFieldKey(int marker_id, MarkerKeyPart part) {
  const char* suffix = part == MarkerKeyPart::kLine ? "_line" : part == MarkerKeyPart::kLabel ? "_label" : "_color";
  return std::string("overlay_marker_") + kMarkerSerialNames[marker_id] + suffix;
}

// The family-wide keys, spelled once for the same reason. These are plain constants rather than a
// function because there is no per-marker axis to vary over.
inline constexpr const char* kMarkersAlphaKey = "overlay_markers_alpha";
inline constexpr const char* kMarkersRadiusKey = "overlay_markers_radius_px";
inline constexpr const char* kMarkersSectionOpenKey = "overlay_markers_section_open";
// The Angular Distance section's fold state, the same kind of key for the same kind of field.
inline constexpr const char* kAngularDistSectionOpenKey = "overlay_angular_dist_section_open";
// The key the same field was written under while the section held only the view circles (before
// the two angular-distance families shared one section). READ-ONLY: a loader accepts it as an
// alias when the current key is absent; nothing writes it, so a re-saved document migrates.
inline constexpr const char* kLegacyAngularDistSectionOpenKey = "overlay_view_dist_section_open";


inline constexpr float kBackgroundOffsetMin = -2.0f, kBackgroundOffsetMax = 2.0f;
inline constexpr float kBackgroundScaleMin = 0.2f, kBackgroundScaleMax = 5.0f;
inline float ClampBackgroundOffset(float v) {
  return std::max(kBackgroundOffsetMin, std::min(kBackgroundOffsetMax, v));
}
inline float ClampBackgroundScale(float v) {
  return std::max(kBackgroundScaleMin, std::min(kBackgroundScaleMax, v));
}
struct SceneDocument {
  // Scene
  SunConfig sun;
  LampConfig lamp;
  bool use_lamp = false;
  SimConfig sim;

  // Renderer (copy model: GuiState owns a single renderer directly).
  // Single-renderer enforced by the GUI; if multi-renderer is ever needed, revisit.
  RenderConfig renderer;

  // Raypath color classes (Raypath color GUI, atop lane-binding C API surface).
  // Physical array order == LUMICE class id == lane binding. `z_order` inside
  // ColorClassConfig is a separate display-only field — the UI list may be
  // rendered in z_order but this vector's order MUST stay stable across
  // reorder-drag operations (see doc/gui/gui-custom-spectrum-and-raypath-color.md §4.0).
  std::vector<ColorClassConfig> raypath_color;
  // Unconfigured documents need no extra accumulation planes until the first assignment.
  bool exclusive_colors = false;
  bool natural_visible = true;
  bool LegacyColors() const { return !exclusive_colors && !raypath_color.empty(); }
  bool HasComposite() const { return exclusive_colors || !raypath_color.empty(); }
  // Default = painter (mirrors core `kDefaultCompositeMode` per doc §4.8). GUI
  // cannot include config/raypath_color_config.hpp per AGENTS.md, so the enum
  // literal is duplicated here and kept in sync with the core default.
  int raypath_color_mode = kDocumentColorPainter;  // _DOMINANT / _ADDITIVE / _PAINTER

  // Aspect ratio (view preference, not simulation parameter — does not call MarkDirty)
  AspectPreset aspect_preset = AspectPreset::kFree;
  bool aspect_portrait = false;

  // Background image overlay (view preference — does not call MarkDirty)
  std::filesystem::path bg_path;
  bool bg_show = false;
  float bg_alpha = 1.0f;
  // 2D pan + zoom of the background image, in normalized image space. The background is pinned to
  // the viewport rectangle, NOT to the sky: it never goes through the lens inverse the simulated
  // frame does, so turning the camera / switching lens_type / changing fov leaves it where it is.
  // That independence is what makes "nudge the photo, look at the gap, turn the camera, nudge
  // again" converge, and it is why a cropped photo whose optical center is off-frame cannot be
  // aligned by elevation/azimuth instead. Identity is (0, 0, 1) = today's hard-coded centered
  // contain fit, which is what an .lmc written before these fields existed deserializes to.
  float bg_offset_x = 0.0f;
  float bg_offset_y = 0.0f;
  float bg_scale = 1.0f;

  // Auxiliary line overlay (view preference — does not call MarkDirty, not in ConfigSnapshot).
  // Each overlay has independent toggles for line and label visibility, allowing
  // line-only / label-only / both / none combinations. The line flags drive the
  // shader uniform path (see app_panels.cpp pp.overlay assignment), the label flags gate the
  // label anchors core computes (AnnotationViewInputFor -> AnnotationAnchors -> the
  // Build*LabelSet family) and, on the export side, the three grid.*_label keys the CLI reads.
  //
  // Tech-debt note: the flat fields below are 21 (5×color + 5×alpha + 9×bool + two angle
  // lists), across five overlay classes: horizon / grid / sun_circles / view_dist / lens_border.
  // The original note said "when a fourth overlay class is added, evaluate collapsing to a
  // substruct (per-overlay { color, alpha, line, label })". The evaluation was done when the
  // fifth class (view_dist) landed, and the verdict was NOT to collapse: the two ring families
  // are the cheapest pair to fold, and even that pair's rename touches 8 source consumers plus 16
  // test files that read these fields by name, for no functional gain to the family being added.
  // The verdict, its numbers, and the condition under which it should be re-asked are recorded in
  // the backlog entry that tracks this debt — this comment only states the outcome, so the two do
  // not drift into two versions of the argument.
  // What the count does not include is the marker family: it WAS four more flat fields
  // (show_zenith_nadir_line + colour + alpha + radius) and is now the substruct the note asks for
  // — MarkerAppearance{show,label,color} in an array indexed by the core marker id. Six reference
  // points forced the question the fourth and fifth overlay classes only raised, because six sets
  // of three flat fields is eighteen names to write out at every one of the five consumers.
  bool show_horizon_line = false;
  bool show_horizon_label = false;
  bool show_grid_line = false;
  bool show_grid_label = false;
  bool show_sun_circles_line = false;
  bool show_sun_circles_label = false;
  std::vector<float> sun_circle_angles = { 22.0f, 46.0f };
  float horizon_color[3] = { 0.8f, 0.2f, 0.2f };
  float grid_color[3] = { 1.0f, 1.0f, 1.0f };
  float sun_circles_color[3] = { 1.0f, 0.9f, 0.3f };
  float horizon_alpha = 0.6f;
  float grid_alpha = 0.3f;
  float sun_circles_alpha = 0.5f;

  // Circles of constant angular distance from the camera's OPTICAL AXIS — the axis-referenced twin
  // of the sun circles above (core: grid.view_dist, LUMICE_ANNOTATION_VIEW_DIST). Same shape field
  // for field, deliberately: one geometry, two centres. There is NO reference-direction field on
  // either side of the seam — the preview shader reads the axis off the view matrix it already
  // uploads, and core derives it from the view's own azimuth/elevation/roll — so the angle list is
  // the whole of what this family adds to the document. Defaults to {22, 46, 90}: toggling the
  // `Line` checkbox on a new document must produce a visible change, not nothing; 22/46 double as
  // common halo radii for framing against the lens centre, and 90 marks the front-hemisphere
  // boundary (the camera's forward 180° of view). Known and accepted: under the default Linear 90°
  // lens the 90° ring sits off-frame, and it coincides with the image-circle border (already drawn
  // by Lens Border) at exactly 180° fisheye / dual-fisheye — it only reads as a distinct curve on a
  // >180° fisheye or the rectangular projection.
  bool show_view_dist_line = false;
  bool show_view_dist_label = false;
  std::vector<float> view_dist_angles = { 22.0f, 46.0f, 90.0f };
  float view_dist_color[3] = { 0.4f, 0.9f, 1.0f };
  float view_dist_alpha = 0.5f;
  // Whether the panel's "Angular Distance" section — the one section holding BOTH families of
  // iso-angular rings, sun-centred (`sun_circle_angles`) and axis-centred (`view_dist_angles`) —
  // is unfolded. Serialized for the same reason markers_section_open below is.
  bool angular_dist_section_open = false;

  // The sky reference points: pixel-space ring markers at N named directions. Indexed BY THE CORE
  // ID — markers[2] is the sun's entry — which is what lets the request,
  // the shader upload, the serializer and the panel all drive off one loop rather than six
  // hand-written blocks. kMarkerDisplayNames / kMarkerSerialNames above are parallel to it and
  // pinned to the same order by the static_asserts beside those tables.
  //
  // Radius and opacity are deliberately NOT per entry: they are family-wide (markers_alpha /
  // markers_radius_px below), the same split LUMICE_MarkerStyle draws for the same reason — a set
  // of reference points reads as a family, colour is what tells its members apart, and a ring at a
  // different size reads as a different KIND of thing rather than as a different point.
  std::array<MarkerAppearance, kDocumentMarkerCount> markers = MakeDefaultMarkers();
  // Family-wide appearance. One pair for all six — see the markers[] comment above.
  float markers_alpha = 0.6f;
  float markers_radius_px = 8.0f;
  // Whether the panel's "Reference Points" section is unfolded. Serialized like every other view
  // preference so a document can carry the section already open, which is the state AC1's
  // "non-default" arm needs to be constructible at all.
  bool markers_section_open = false;

  // Lens border. Outlines the projection's own
  // valid image circle, which is otherwise pure black and indistinguishable from the
  // background. Only the fisheye family has one — see LensHasBorder() in
  // gui_constants.hpp for the authoritative set. There is no radius field: the shader
  // derives the circle from lens type / FOV / resolution.
  bool show_lens_border_line = false;
  float lens_border_color[3] = { 0.3f, 0.7f, 1.0f };
  float lens_border_alpha = 0.6f;

  bool right_panel_collapsed = false;
  // Edit modal layout (view preference). The modal has exactly two shapes and this one bit picks
  // between them: true = Compact (preview on top, the three sections stacked below in a tab bar);
  // false = Expanded (preview + Crystal in a left column, Axis over Filter in a right column, no
  // tab bar — all three sections visible at once, at the cost of nearly all preview visibility).
  // Persisted to .lmc alongside right_panel_collapsed.
  //
  // Two things about this field are deliberate and easy to trip over:
  //   * The JSON key stays "modal_layout_vertical" while the member is named modal_layout_compact.
  //     The old name described the Compact shape's geometry, and the bit means the same thing it
  //     always did for true, so keeping the key costs nothing and buys a zero-migration read path
  //     for every .lmc already on disk. Do not "fix" the key without a reader-side migration.
  //   * false used to select a side-by-side tab layout, which no longer exists. Opening an
  //     older document saved with false therefore shows Expanded — the closest successor — rather
  //     than what it was saved as. This is an intended, one-time behavior change.
  bool modal_layout_compact = true;

  StableIdPool<CrystalId, CrystalConfig> crystals;
  StableIdPool<FilterId, FilterConfig> filters;
  std::vector<Layer> layers;
  uint64_t next_entry_id = 1;
  uint64_t next_layer_id = 1;

  // Assign missing IDs after legacy imports/builders, preserving every live identity.
  void EnsureEntityIds();
  EntryId NewEntryId() { return EntryId{ next_entry_id++ }; }
  struct Position {
    int layer_idx = -1;
    int entry_idx = -1;
  };
  Position Locate(EntryId id) const;
  EntryCard* Find(EntryId id);
  const EntryCard* Find(EntryId id) const;
};

inline LightSpectrum& ActiveSpectrum(SceneDocument& state) {
  return state.use_lamp ? static_cast<LightSpectrum&>(state.lamp) : static_cast<LightSpectrum&>(state.sun);
}
inline const LightSpectrum& ActiveSpectrum(const SceneDocument& state) {
  return ActiveSpectrum(const_cast<SceneDocument&>(state));
}
inline float ActiveLightAltitude(const SceneDocument& state) {
  return state.use_lamp ? state.lamp.altitude : state.sun.altitude;
}
template <typename Snapshot>
inline bool ActiveLightMatches(const SceneDocument& state, const Snapshot& baseline) {
  return state.use_lamp == baseline.use_lamp &&
         (state.use_lamp ? state.lamp == baseline.lamp : state.sun == baseline.sun);
}

struct EntryEditorSession {
  std::optional<EntryId> active_entry;
  ArmedMode armed_mode;
  std::optional<EntryId> LinkSource() const {
    const auto* link = armed_mode.Get<LinkPick>();
    return link ? std::optional<EntryId>{ EntryId{ link->source } } : std::nullopt;
  }
  std::optional<EntryId> last_created_entry;
  uint64_t created_entry_seq = 0;
};

// Editor equality retains raw drafts; execution projections consume only compiled rows.
SummandText CompileSummand(std::string text, int kind);
std::vector<Layer> CompiledLayers(const std::vector<Layer>& layers,
                                  const StableIdPool<FilterId, FilterConfig>& filters);
FilterConfig CompiledFilter(const FilterConfig& filter);
FilterConfig FilterForProject(const FilterConfig& filter);

bool CompiledFiltersEqual(const StableIdPool<FilterId, FilterConfig>& a, const StableIdPool<FilterId, FilterConfig>& b);

inline const char* CrystalTypeName(CrystalType type) {
  return type == CrystalType::kPrism ? "Prism" : "Pyramid";
}

// The one spelling of "which crystal is this": `#N` (pool id), then the user's name when it has
// one, then the type. Both the entry card's first row and the Colors window's crystal combos /
// class summaries render it, so a user reading `#2 · plate · Prism` in the Colors window can find
// the same string on a card.
//
// `#N` is ALWAYS present and is never replaced by the name, even when there is one: nothing stops
// two crystals from carrying the same name, and two identical entries in a combo are worse than an
// id-only label. N is the pool index (GuiState::crystals), which is the key the color refs actually
// store — it is sparse (the pool is append-only; deleting a card never reclaims its slot) but
// stable, and compacting it to make the numbers prettier would rewrite every ref's key and make the
// number move whenever an unrelated card is deleted.
inline std::string FormatCrystalIdentity(const SceneDocument& state, int pool_id) {
  std::string out = "#" + std::to_string(pool_id);
  if (!state.crystals.Contains(pool_id)) {
    // The id still leads: a dangling ref's whole diagnostic value is WHICH id dangles.
    return out + " <missing>";
  }
  const CrystalConfig& cr = state.crystals[static_cast<size_t>(pool_id)];
  if (!cr.name.empty()) {
    out += " · " + cr.name;
  }
  out += " · ";
  out += CrystalTypeName(cr.type);
  return out;
}

}  // namespace lumice::gui
