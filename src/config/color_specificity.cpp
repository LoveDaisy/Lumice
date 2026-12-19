#include <array>
#include <map>
#include <set>
#include <stdexcept>
#include <tuple>
#include <vector>

#include "config/color_class_table.hpp"
#include "config/color_gate_table.hpp"
#include "config/proj_config.hpp"
#include "core/crystal.hpp"
#include "core/raypath.hpp"

namespace lumice {
namespace {
using Word = std::vector<IdType>;
using Cell = std::tuple<size_t, IdType, IdType>;
using Masks = std::set<unsigned>;
constexpr IdType kLabels[] = { 1, 2, 3, 4, 5, 6, 7, 8, 13, 14, 15, 16, 17, 18, 23, 24, 25, 26, 27, 28 };

// Quotient the word language by exactly the distinctions observable by refs.
// A length/endpoints cell contains named words (including their orbits) and
// possibly other words. Only the named words can set exact-path bits.
Masks SegmentMasks(const ScatteringSetting& entry, const ColorGateTable& gates) {
  const auto& axis = entry.crystal_.axis_;
  const auto d = detail::DeriveDSymmetryParams(axis);
  const auto label = DeriveSymmetryGating(SymmetrySemantics::kLabel, kFullHexagonalSymmetry, axis);
  std::map<Word, unsigned> named;
  std::map<Cell, unsigned> endpoints;
  std::set<size_t> lengths{ 1, 2, 3 };
  unsigned whole = 0;
  for (const auto& gate : gates.entries_) {
    if (gate.population_ != entry.population_)
      continue;
    const unsigned bit = 1u << gate.bit_;
    auto expand = [&](const Word& word) {
      return ExpandRaypathByPeriod(word, gate.symmetry_, d.sigma_a, d.d_applicable, label.p_retained,
                                   label.b_applicable, kHexagonalFnPeriod, label.geom);
    };
    if (const auto* path = std::get_if<RaypathFilterParam>(&gate.predicate_)) {
      const auto n = path->raypath_.size();
      if (!n || n > RaypathRecorder::kInlineCap)
        throw std::invalid_argument("Colors: literal path must fit the inline filter recorder (1..15 faces)");
      lengths.insert(n);
      lengths.insert(n + 1);
      for (const auto& w : expand(path->raypath_))
        named[w] |= bit;
    } else if (const auto* ee = std::get_if<EntryExitFilterParam>(&gate.predicate_)) {
      Word ends;
      if (ee->entry_)
        ends.push_back(*ee->entry_);
      if (ee->exit_)
        ends.push_back(*ee->exit_);
      const auto last = ee->max_len_.value_or(kMaxHits);
      lengths.insert(ee->min_len_);
      lengths.insert(last + 1);
      // Expand a joint entry/exit with the SAME element, never the product
      // of two orbits. Zero denotes an unconstrained end.
      for (const auto& pair : expand(ends)) {
        for (size_t n = ee->min_len_; n <= last; ++n) {
          endpoints[{ n, ee->entry_ ? pair.front() : 0, ee->exit_ ? pair.back() : 0 }] |= bit;
        }
      }
    } else if (std::holds_alternative<NoneFilterParam>(gate.predicate_)) {
      whole |= bit;
    } else {
      throw std::invalid_argument("Colors: expected a path, entry_exit or whole predicate");
    }
  }
  if (named.empty() && endpoints.empty())
    return { whole };
  auto lookup = [&](Cell key) {
    auto it = endpoints.find(key);
    return it == endpoints.end() ? 0u : it->second;
  };
  auto base = [&](size_t n, IdType a, IdType b) {
    return whole | lookup({ n, 0, 0 }) | lookup({ n, a, 0 }) | lookup({ n, 0, b }) | lookup({ n, a, b });
  };
  Masks masks;
  std::map<Cell, size_t> used;
  for (const auto& [w, bits] : named) {
    masks.insert(base(w.size(), w.front(), w.back()) | bits);
    ++used[{ w.size(), w.front(), w.back() }];
  }
  for (size_t n : lengths) {
    if (n > kMaxHits)
      continue;
    size_t capacity = 1;
    for (size_t k = 2; k < n && capacity <= named.size(); ++k)
      capacity *= std::size(kLabels);
    for (auto a : kLabels)
      for (auto b : kLabels) {
        if (n == 1 && a != b)
          continue;
        auto it = used.find({ n, a, b });
        if (it == used.end() || it->second < capacity)
          masks.insert(base(n, a, b));
      }
  }
  return masks;
}
}  // namespace

void CompileSpecificity(const SceneConfig& scene, const ColorGateTable& gates, unsigned populations,
                        ColorProgram& program) {
  // Exactly one placement per segment. A complete path may end after any
  // layer; no skipping intermediate layers, even ones with no colour refs.
  Masks prefixes{ 0 };
  std::array<unsigned, 16> counterexamples{};
  for (const auto& layer : scene.ms_) {
    Masks segments;
    for (const auto& entry : layer.setting_) {
      auto masks = SegmentMasks(entry, gates);
      segments.insert(masks.begin(), masks.end());
    }
    Masks next;
    for (auto prefix : prefixes)
      for (auto segment : segments) {
        auto mask = prefix | segment;
        if (!next.insert(mask).second)
          continue;
        auto hits = ColorMatches(program, mask);
        for (unsigned i = 0; i < 16; ++i)
          if (hits & (1u << i))
            counterexamples[i] |= ~hits;
      }
    prefixes.swap(next);
  }
  for (unsigned i = 0; i < 16; ++i) {
    // Custom beats whole unconditionally. Within either tier, only a
    // strict subset wins (e.g. L2 implies a single-entry L1, not vice versa).
    const bool whole = (populations & (1u << i)) != 0;
    program.suppress[i] = whole ? 0u : populations;
    for (unsigned j = 0; j < 16; ++j) {
      if (whole != ((populations & (1u << j)) != 0))
        continue;
      if (!(counterexamples[i] & (1u << j)) && (counterexamples[j] & (1u << i)))
        program.suppress[i] |= 1u << j;
    }
  }
}
}  // namespace lumice
