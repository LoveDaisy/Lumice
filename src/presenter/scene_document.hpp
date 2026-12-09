#pragma once

#include <algorithm>
#include <cassert>
#include <cstdint>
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

#include "include/lumice_editor.h"
#include "include/lumice_scene.h"

namespace lumice::gui {

// IDs are document-local values, never positions or serialized identities.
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

inline int AxisDistTypeToWire(AxisDistType type) {
  static_assert(static_cast<int>(AxisDistType::kCount) == 5, "Update AxisDistTypeToWire when adding new AxisDistType");
  switch (type) {
    case AxisDistType::kGauss:
      return LUMICE_DIST_GAUSS;
    case AxisDistType::kUniform:
      return LUMICE_DIST_UNIFORM;
    case AxisDistType::kZigzag:
      return LUMICE_DIST_ZIGZAG;
    case AxisDistType::kLaplacian:
      return LUMICE_DIST_LAPLACIAN;
    case AxisDistType::kGaussLegacy:
      return LUMICE_DIST_GAUSS_LEGACY;
    case AxisDistType::kCount:
      break;
  }
  return LUMICE_DIST_GAUSS;
}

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

inline LUMICE_Distribution ToLumiceDistribution(const ShapeDist& src) {
  return LUMICE_Distribution{ static_cast<int>(src.type), src.center, src.spread };
}

static_assert(static_cast<int>(ShapeDistType::kNoRandom) == LUMICE_DIST_NO_RANDOM,
              "ShapeDistType/LUMICE_DIST_* misaligned");
static_assert(static_cast<int>(ShapeDistType::kUniform) == LUMICE_DIST_UNIFORM,
              "ShapeDistType/LUMICE_DIST_* misaligned");
static_assert(static_cast<int>(ShapeDistType::kGauss) == LUMICE_DIST_GAUSS, "ShapeDistType/LUMICE_DIST_* misaligned");
static_assert(static_cast<int>(ShapeDistType::kZigzag) == LUMICE_DIST_ZIGZAG, "ShapeDistType/LUMICE_DIST_* misaligned");
static_assert(static_cast<int>(ShapeDistType::kLaplacian) == LUMICE_DIST_LAPLACIAN,
              "ShapeDistType/LUMICE_DIST_* misaligned");
static_assert(static_cast<int>(ShapeDistType::kGaussLegacy) == LUMICE_DIST_GAUSS_LEGACY,
              "ShapeDistType/LUMICE_DIST_* misaligned");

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

static_assert(LUMICE_SHAPE_SCALAR_FACE_5 == LUMICE_SHAPE_SCALAR_FACE_0 + 5 &&
                  LUMICE_SHAPE_SCALAR_COUNT == LUMICE_SHAPE_SCALAR_FACE_0 + 6,
              "LUMICE_SHAPE_SCALAR_FACE_* must be six contiguous slots ending the index space");
inline const ShapeDist& ShapeScalarAt(const CrystalConfig& c, int slot) {
  switch (slot) {
    case LUMICE_SHAPE_SCALAR_HEIGHT:
      return c.height;
    case LUMICE_SHAPE_SCALAR_UPPER_H:
      return c.upper_h;
    case LUMICE_SHAPE_SCALAR_PRISM_H:
      return c.prism_h;
    case LUMICE_SHAPE_SCALAR_LOWER_H:
      return c.lower_h;
    default:
      assert(slot >= LUMICE_SHAPE_SCALAR_FACE_0 && slot < LUMICE_SHAPE_SCALAR_COUNT);
      return c.face_distance[slot - LUMICE_SHAPE_SCALAR_FACE_0];
  }
}
inline ShapeDist& ShapeScalarAt(CrystalConfig& c, int slot) {
  return const_cast<ShapeDist&>(ShapeScalarAt(static_cast<const CrystalConfig&>(c), slot));
}

inline void FillSyncGroupArray(const CrystalConfig& c, int sync_group[LUMICE_SHAPE_SCALAR_COUNT]) {
  for (int slot = 0; slot < LUMICE_SHAPE_SCALAR_COUNT; slot++) {
    sync_group[slot] = ShapeScalarAt(c, slot).sync_group;
  }
}

inline void ApplySyncGroupArray(const int sync_group[LUMICE_SHAPE_SCALAR_COUNT], CrystalConfig& c) {
  for (int slot = 0; slot < LUMICE_SHAPE_SCALAR_COUNT; slot++) {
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

inline std::string FormatEntryExitFactorText(const EntryExitParams& ep) {
  std::string out = "entry:" + ep.entry_text;
  if (!ep.exit_text.empty()) {
    out += " & exit:" + ep.exit_text;
  }
  if (ep.length_mode == 1) {
    out += " & len:" + std::to_string(ep.min_len);
  } else if (ep.length_mode == 2) {
    out += " & len:<=" + std::to_string(ep.max_len);
  } else if (ep.length_mode == 3) {
    out += " & len:" + std::to_string(ep.min_len) + "-" + std::to_string(ep.max_len);
  }
  return out;
}

// Raw editor text and compiled semantics have distinct lifetimes; an invalid draft has no factors.
struct SummandText {
  std::string text;
  std::vector<Factor> factors;

  friend bool operator==(const SummandText& a, const SummandText& b) { return a.text == b.text; }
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

// Identity is session-only and excluded from executable-value equality.
struct EntryCard {
  int crystal_id = 0;
  std::optional<int> filter_id;
  float proportion = 100.0f;

  bool enabled = true;
  EntryId id;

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


struct SceneDocument {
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

struct EntryEditorSession {
  std::optional<EntryId> active_entry;
  std::optional<EntryId> pick_link_source;
  std::optional<EntryId> last_created_entry;
  uint64_t created_entry_seq = 0;
};

// Editor equality retains raw drafts; execution projections consume only compiled rows.
SummandText CompileSummand(std::string text, LUMICE_CrystalKind kind);
std::vector<Layer> CompiledLayers(const std::vector<Layer>& layers,
                                  const StableIdPool<FilterId, FilterConfig>& filters);
FilterConfig CompiledFilter(const FilterConfig& filter);
bool CompiledFiltersEqual(const StableIdPool<FilterId, FilterConfig>& a, const StableIdPool<FilterId, FilterConfig>& b);

}  // namespace lumice::gui
