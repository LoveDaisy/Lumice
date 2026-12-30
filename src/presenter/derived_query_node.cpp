#include "presenter/derived_query_node.hpp"

#include <algorithm>

namespace lumice::presenter {
struct QueryDependency::State {
  std::vector<std::weak_ptr<State>> dependents;
  std::function<void(bool)> invalidate;
};
QueryDependency::QueryDependency() : state_(std::make_shared<State>()) {}
QueryDependency::~QueryDependency() {
  InvalidateDependents(true);
}
void QueryDependency::DependsOn(QueryDependency& upstream) {
  upstream.state_->dependents.push_back(state_);
}
void QueryDependency::OnInvalidation(std::function<void(bool)> callback) {
  state_->invalidate = std::move(callback);
}
void QueryDependency::InvalidateDependents(bool join) {
  auto& edges = state_->dependents;
  edges.erase(std::remove_if(edges.begin(), edges.end(), [](const auto& edge) { return edge.expired(); }), edges.end());
  for (const auto& edge : edges) {
    if (auto child = edge.lock()) {
      child->invalidate(join);
    }
  }
}
}  // namespace lumice::presenter
