#include "analytic/curve_refinement.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <vector>

namespace lumice::analytic {

int RefinePoseCurve(PoseCurve* curve, const CurveRefinementCallbacks& cb, const CurveRefinementParams& params,
                    const AxisPoseDensity* density) {
  const auto refinable = [&](const CurveSegment& seg) {
    return seg.kind == CurveSegmentKind::kArc || curve->kind == PoseCurveKind::kSkyFiber;
  };
  if (curve->nodes.size() >= params.max_nodes || curve->nodes.size() < 2 ||
      std::none_of(curve->segments.begin(), curve->segments.end(), refinable)) {
    return 0;
  }
  if (std::adjacent_find(curve->nodes.begin(), curve->nodes.end(), [](const PoseCurveNode& a, const PoseCurveNode& b) {
        return !(b.arclength > a.arclength);
      }) != curve->nodes.end()) {
    return 0;  // retain degenerate input verbatim rather than dropping equal-key nodes
  }
  struct Sample {
    PoseCurveNode node;
    std::array<double, 4> values;
  };
  std::array<double, 4> peaks{};
  auto sample = [&](PoseCurveNode node) {
    Sample out{ node, cb.quantities(node) };
    std::array<double, 9> pose;
    std::copy_n(node.pose, 9, pose.begin());
    out.values[3] = density ? density->Evaluate(pose).value : std::numeric_limits<double>::quiet_NaN();
    for (size_t k = 0; k < peaks.size(); ++k) {
      if (std::isfinite(out.values[k])) {
        peaks[k] = std::max(peaks[k], out.values[k]);
      }
    }
    return out;
  };
  std::map<double, Sample> nodes;
  for (const auto& node : curve->nodes) {
    nodes.emplace(node.arclength, sample(node));
  }
  auto arc_at = [&](double s) {
    return std::any_of(curve->segments.begin(), curve->segments.end(), [&](const CurveSegment& seg) {
      return refinable(seg) && s > curve->nodes[seg.start_idx].arclength && s < curve->nodes[seg.end_idx].arclength;
    });
  };
  if (cb.event_node) {
    for (const auto& event : curve->events) {
      if (nodes.size() >= params.max_nodes) {
        break;
      }
      if ((event.kind != CurveEventKind::kTirOnset && event.kind != CurveEventKind::kCusp &&
           event.kind != CurveEventKind::kStationaryPoint && event.kind != CurveEventKind::kCorridorCutoff) ||
          !arc_at(event.arclength)) {
        continue;
      }
      const auto right = nodes.lower_bound(event.arclength);
      const double separation = curve->kind == PoseCurveKind::kSkyFiber ? 0.0 : 1e-6;
      if (right == nodes.end() || right == nodes.begin() || right->first - event.arclength <= separation ||
          event.arclength - std::prev(right)->first <= separation) {
        continue;
      }
      auto node = cb.event_node(event);
      if (node) {
        node->arclength = event.arclength;
        nodes.emplace(event.arclength, sample(*node));
      }
    }
  }
  const int budget = static_cast<int>(
      std::min(static_cast<std::size_t>(std::max(0, params.node_budget)), params.max_nodes - nodes.size()));
  using Iter = decltype(nodes)::iterator;
  struct Edge {
    Iter left;
    Iter right;
    Sample mid;
    double error = 0;
    bool operator<(const Edge& other) const { return error < other.error; }
  };
  auto error = [&](const Edge& edge) {
    double result = 0;
    const double u = (edge.mid.node.arclength - edge.left->first) / (edge.right->first - edge.left->first);
    for (size_t k = 0; k < peaks.size(); ++k) {
      const double floor = std::max(peaks[k] * 1e-6, 1e-12);
      const double a = edge.left->second.values[k], b = edge.right->second.values[k], m = edge.mid.values[k];
      if (!std::isfinite(a) || !std::isfinite(b) || !std::isfinite(m)) {
        continue;  // unavailable channels cannot certify a shape
      }
      const auto log_value = [&](double v) { return std::log10(std::max(v, floor)); };
      result = std::max(result, std::fabs(log_value(m) - ((1 - u) * log_value(a) + u * log_value(b))));
      // Hidden open/closed pockets deserve priority, but invisible sub-floor tails do not.
      if ((a <= floor && b <= floor && m > floor) || (a > floor && b > floor && m <= floor)) {
        result = std::max(result, 1.0);
      }
    }
    return result;
  };
  std::priority_queue<Edge> heap;
  auto probe = [&](Iter left, Iter right) {
    if (right->first - left->first <= params.min_step || !arc_at(0.5 * (left->first + right->first))) {
      return;
    }
    auto mid = cb.midpoint(left->second.node, right->second.node);
    if (!mid || !(mid->arclength > left->first && mid->arclength < right->first)) {
      return;
    }
    Edge edge{ left, right, sample(*mid) };
    edge.error = error(edge);
    heap.push(std::move(edge));
  };
  auto rekey = [&] {
    std::vector<Edge> edges;
    while (!heap.empty()) {
      edges.push_back(heap.top());
      heap.pop();
      edges.back().error = error(edges.back());
    }
    heap = std::priority_queue<Edge>(std::less<Edge>(), std::move(edges));
  };
  if (budget > 0) {
    for (auto left = nodes.begin(), right = std::next(left); right != nodes.end(); left = right++) {
      probe(left, right);
    }
    rekey();  // all coarse midpoint peaks now contribute to the same ruler
  }
  int added = 0;
  while (!heap.empty() && heap.top().error > params.tolerance && added < budget) {
    const auto edge = heap.top();
    heap.pop();
    const auto mid = nodes.emplace(edge.mid.node.arclength, edge.mid).first;
    ++added;
    if (added < budget) {
      const auto old_peaks = peaks;
      probe(edge.left, mid);
      probe(mid, edge.right);
      if (old_peaks != peaks) {
        rekey();  // discovered peaks raise floors without re-evaluating any samples
      }
    }
  }
  std::vector<double> coordinates, arclengths;
  std::vector<PoseCurveNode> refined;
  double s = curve->nodes.front().arclength;
  for (const auto& entry : nodes) {
    if (!refined.empty()) {
      s += cb.distance ? cb.distance(refined.back(), entry.second.node) : entry.first - coordinates.back();
    }
    coordinates.push_back(entry.first);
    arclengths.push_back(s);
    refined.push_back(entry.second.node);
    refined.back().arclength = s;
  }
  for (auto& seg : curve->segments) {
    const auto index = [&](int old) {
      return static_cast<int>(std::lower_bound(coordinates.begin(), coordinates.end(), curve->nodes[old].arclength) -
                              coordinates.begin());
    };
    seg.start_idx = index(seg.start_idx);
    seg.end_idx = index(seg.end_idx);
  }
  for (auto& event : curve->events) {
    const auto it = std::lower_bound(coordinates.begin(), coordinates.end(), event.arclength);
    const size_t i = static_cast<size_t>(it - coordinates.begin());
    if (i == 0) {
      event.arclength = arclengths.front();
    } else if (i == coordinates.size()) {
      event.arclength = arclengths.back();
    } else if (*it == event.arclength) {
      event.arclength = arclengths[i];
    } else {
      const double u = (event.arclength - coordinates[i - 1]) / (coordinates[i] - coordinates[i - 1]);
      event.arclength = arclengths[i - 1] + u * (arclengths[i] - arclengths[i - 1]);
    }
  }
  curve->nodes = std::move(refined);
  return added;
}

}  // namespace lumice::analytic
