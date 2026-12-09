#pragma once

#include <cstdint>
#include <optional>
#include <variant>

namespace lumice::gui {

enum class AngularDistFamily;
struct LinkPick {
  uint64_t source;
  bool operator==(LinkPick other) const { return source == other.source; }
};
struct BgColorPick {
  bool operator==(BgColorPick) const { return true; }
};
struct AngularDistPick {
  AngularDistFamily family;
  bool operator==(AngularDistPick other) const { return family == other.family; }
};
struct AnalyzePointPick {
  bool operator==(AnalyzePointPick) const { return true; }
};

// Session-only ownership: no pair of pick intents can coexist. The release guard belongs to
// the press, not the mode, and therefore survives replacement or disarming until its release.
class ArmedMode {
 public:
  template <typename Mode>
  bool Is() const {
    return std::holds_alternative<Mode>(mode_);
  }
  template <typename Mode>
  const Mode* Get() const {
    return std::get_if<Mode>(&mode_);
  }
  template <typename Mode>
  void Arm(Mode mode) {
    mode_ = mode;
  }
  template <typename Mode>
  void Toggle(Mode mode) {
    if (const auto* current = Get<Mode>(); current && *current == mode) {
      Disarm();
    } else {
      Arm(mode);
    }
  }
  bool Active() const { return !Is<std::monostate>(); }
  void Disarm() { mode_ = std::monostate{}; }
  void FinishPress(int button) {
    Disarm();
    swallowed_button_ = button;
  }
  bool Swallowing() const { return swallowed_button_.has_value(); }
  std::optional<int> SwallowedButton() const { return swallowed_button_; }
  void Release(int button) {
    if (swallowed_button_ == button) {
      swallowed_button_.reset();
    }
  }
  void Reset() {
    Disarm();
    swallowed_button_.reset();
  }

 private:
  std::variant<std::monostate, LinkPick, BgColorPick, AngularDistPick, AnalyzePointPick> mode_;
  std::optional<int> swallowed_button_;
};

enum class EscapeLayer { kNone, kText, kModal, kArmedMode };
// Inputs are framework observations, not another ownership store. Exactly one layer wins.
inline EscapeLayer RouteEscape(bool pressed, bool text_claim, bool modal_claim, ArmedMode& mode) {
  if (!pressed) {
    return EscapeLayer::kNone;
  }
  if (text_claim) {
    return EscapeLayer::kText;
  }
  if (modal_claim) {
    return EscapeLayer::kModal;
  }
  if (mode.Active()) {
    mode.Disarm();
    return EscapeLayer::kArmedMode;
  }
  return EscapeLayer::kNone;
}

}  // namespace lumice::gui
