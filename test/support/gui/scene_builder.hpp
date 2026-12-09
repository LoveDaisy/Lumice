#pragma once

#include <utility>

#include "gui/gui_state.hpp"

namespace lumice::test {

// No ImGui or engine allocation. Mutations are confined to this builder's value.
class SceneBuilder {
 public:
  SceneBuilder() : state_(gui::InitDefaultState()) {}
  SceneBuilder& Empty() {
    state_.crystals.clear();
    state_.filters.clear();
    state_.layers.clear();
    return *this;
  }
  SceneBuilder& Crystal(gui::CrystalConfig crystal) {
    state_.crystals.push_back(std::move(crystal));
    return *this;
  }
  SceneBuilder& Layer(float probability = 0) {
    state_.layers.push_back({ probability, {} });
    return *this;
  }
  SceneBuilder& Entry(int crystal_id, float proportion = 100, bool enabled = true) {
    if (state_.layers.empty()) {
      Layer();
    }
    state_.layers.back().entries.push_back({ crystal_id, std::nullopt, proportion, enabled });
    return *this;
  }
  template <typename Edit>
  SceneBuilder& With(Edit&& edit) {
    edit(state_);
    return *this;
  }
  gui::GuiState Build() const {
    auto result = state_;
    result.EnsureEntityIds();
    return result;
  }

 private:
  gui::GuiState state_;
};

}  // namespace lumice::test
