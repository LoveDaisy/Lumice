#pragma once

#include <type_traits>

#include "include/lumice_engine.h"
#include "presenter/filter_text.hpp"

namespace lumice::gui {

// The composition test checks each limit against actual engine commits.
inline constexpr size_t kExclusiveMaxClasses = 16;
static_assert(kExclusiveMaxClasses == std::extent_v<decltype(LUMICE_ColorAssignment::class_y)>);
inline constexpr size_t kExclusiveMaxGroupsPerPopulation = 4;
inline constexpr size_t kExclusiveMaxTerms = 32;
inline constexpr size_t kExclusiveMaxConditions = 16;
inline constexpr size_t kExclusiveMaxPerGroup = 8;
inline constexpr size_t kExclusiveMaxFaces = LUMICE_MAX_CONFIG_RAYPATH_LEN;

// Physical slots bind server lanes. Display ordering must never move those slots.
std::vector<size_t> ColorClassDisplayOrder(const SceneDocument& document);
void CompactZOrder(SceneDocument& document);
void SwapZOrder(SceneDocument& document, size_t a, size_t b);
bool AnySolo(const std::vector<ColorClassConfig>& classes);
bool EffectiveVisible(const ColorClassConfig& cls, bool any_solo);
void HandleEyeClick(std::vector<ColorClassConfig>& classes, size_t phys, bool alt_down);
// Unknown signal indices do not count as confirmed misses; empty classes do not warn.
bool NoVisibleMatchedColorClass(const SceneDocument& document, const std::vector<int>& signal_flags);

void SetRefMatchAll(ColorClassRefConfig& ref, bool match_all);
bool IsRefSymmetryEditable(const ColorClassRefConfig& ref);
GuiValidationResult ValidateSingleAtomText(const std::string& text);
ColorClassConfig BuildClassFromFilter(int layer_idx, int crystal_pool_id, const FilterConfig& filter,
                                      int& skipped_rows);
std::vector<int> CrystalPoolsInLayer(const SceneDocument& document, int layer_idx);
enum class ColorRefResolution { kResolved, kLayerMissing, kCrystalNotInLayer };
ColorRefResolution ResolveColorRef(const SceneDocument& document, const ColorClassRefConfig& ref);

struct ColorFilterPlacement {
  int layer_idx;
  int entry_idx;
  int crystal_pool_id;
  int filter_id;
};
std::vector<ColorFilterPlacement> CollectPlacementsWithFilter(const SceneDocument& document);

// Mutations write only the document. Reconciliation, server publication and clocks belong to the host.
using HaloColor = std::array<float, 3>;
std::optional<size_t> PopulationPaint(const SceneDocument& document, EntryId id);
std::optional<size_t> FindPaint(const SceneDocument& document, uint32_t created);
std::string ColorFactorText(const Factor& factor);
std::string ValidateColorCondition(const std::string& text);
// Exclusive conditions never address a legacy layer or crystal slot.
inline constexpr char kDefaultColorPredicate[] = "3-5";
ColorClassRefConfig NewPopulationCondition(uint32_t population, std::string predicate = kDefaultColorPredicate);
std::string CopyFilterConditions(const FilterConfig& filter, uint32_t population, ColorClassConfig& result);

class ColorClassPresenter {
 public:
  explicit ColorClassPresenter(SceneDocument& document) : document_(document) {}
  std::string CheckCapacity(size_t count = 1) const;
  size_t Assign(ColorClassConfig cls, HaloColor color);
  void RemoveMissingBases();
  void RestoreNatural(EntryId id);
  size_t AddClass(ColorClassConfig cls = {});
  bool DeleteClass(size_t physical);
  void ClearClasses();
  bool MovePriority(size_t physical, int delta);
  bool InsertPriority(size_t physical, size_t target, bool insert_after);
  void AddRef(ColorClassConfig& cls) const;
  static bool DeleteRef(ColorClassConfig& cls, size_t index);
  static bool SetCombine(ColorClassConfig& cls, int combine);
  bool SetRefLayer(ColorClassRefConfig& ref, int layer) const;
  static bool SetPredicate(ColorClassRefConfig& ref, const std::string& text);
  size_t ImportFilter(const ColorFilterPlacement& placement, int& skipped_rows);

 private:
  SceneDocument& document_;
};

}  // namespace lumice::gui
