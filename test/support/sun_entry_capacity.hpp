#ifndef TEST_SUPPORT_SUN_ENTRY_CAPACITY_H_
#define TEST_SUPPORT_SUN_ENTRY_CAPACITY_H_

#include "config/filter_config.hpp"

namespace lumice::test {

// Four equivalent length-constrained forms, with an optional basal OR branch.
inline FilterConfig CapacityEntryFilter(size_t length, uint8_t symmetry, FilterConfig::Action action, int form) {
  RaypathFilterParam literal{};
  for (size_t i = 0; i < length; ++i)
    literal.raypath_.push_back(i % 2 ? 6 : 3);
  FilterConfig config{};
  config.symmetry_ = symmetry;
  config.action_ = action;
  config.param_ = SimpleFilterParam{ literal };
  if (form) {
    ComplexFilterParam expression{};
    expression.filters_ = { { { 1, literal } } };
    if (form <= 2) {
      EntryExitFilterParam bound{};
      bound.min_len_ = length;
      expression.filters_[0].push_back({ 2, bound });
    }
    if (form >= 2)
      expression.filters_.push_back({ { 3, RaypathFilterParam{ { 1, 1 } } } });
    config.param_ = expression;
  }
  return config;
}

}  // namespace lumice::test

#endif  // TEST_SUPPORT_SUN_ENTRY_CAPACITY_H_
