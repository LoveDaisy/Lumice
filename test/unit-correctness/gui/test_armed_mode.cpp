#include <gtest/gtest.h>

#include "presenter/armed_mode.hpp"
#include "presenter/scene_document.hpp"

namespace lumice::gui {
namespace {

TEST(ArmedMode, ReplacingAnIntentOwnsExactlyOneSlot) {
  ArmedMode mode;
  EXPECT_FALSE(mode.Active());
  mode.Arm(LinkPick{ 42 });
  EXPECT_EQ(mode.Get<LinkPick>()->source, 42u);
  mode.Arm(BgColorPick{});
  EXPECT_FALSE(mode.Is<LinkPick>());
  EXPECT_TRUE(mode.Is<BgColorPick>());
  mode.Arm(AngularDistPick{ AngularDistFamily::kSun });
  EXPECT_FALSE(mode.Is<BgColorPick>());
  EXPECT_EQ(mode.Get<AngularDistPick>()->family, AngularDistFamily::kSun);
  mode.Arm(AnalyzePointPick{});
  EXPECT_FALSE(mode.Is<AngularDistPick>());
  EXPECT_TRUE(mode.Is<AnalyzePointPick>());
  mode.Arm(LinkPick{ 7 });
  EXPECT_FALSE(mode.Is<AnalyzePointPick>());
  EXPECT_EQ(mode.Get<LinkPick>()->source, 7u);
}

TEST(ArmedMode, ToggleComparesTheIntentAndResetDropsSessionState) {
  ArmedMode mode;
  mode.Toggle(AngularDistPick{ AngularDistFamily::kSun });
  mode.Toggle(AngularDistPick{ AngularDistFamily::kView });
  EXPECT_EQ(mode.Get<AngularDistPick>()->family, AngularDistFamily::kView);
  mode.Toggle(AngularDistPick{ AngularDistFamily::kView });
  EXPECT_FALSE(mode.Active());
  mode.Toggle(BgColorPick{});
  mode.Toggle(BgColorPick{});
  EXPECT_FALSE(mode.Active());
  mode.FinishPress(1);
  mode.Arm(LinkPick{ 9 });
  mode.Reset();
  EXPECT_FALSE(mode.Active());
  EXPECT_FALSE(mode.Swallowing());
}

TEST(ArmedMode, ReleaseGuardBelongsToItsPressNotItsMode) {
  ArmedMode mode;
  mode.Arm(AngularDistPick{ AngularDistFamily::kSun });
  mode.FinishPress(1);
  EXPECT_FALSE(mode.Active());
  mode.Arm(BgColorPick{});
  mode.Disarm();
  mode.Release(0);
  EXPECT_TRUE(mode.Swallowing());
  mode.Release(1);
  EXPECT_FALSE(mode.Swallowing());
  mode.FinishPress(0);
  mode.Release(1);
  EXPECT_TRUE(mode.Swallowing());
  mode.Release(0);
  EXPECT_FALSE(mode.Swallowing());
}

TEST(ArmedMode, EscapeConsumesOnlyTheHighestEligibleLayer) {
  for (bool pressed : { false, true }) {
    for (bool text : { false, true }) {
      for (bool modal : { false, true }) {
        ArmedMode mode;
        mode.Arm(LinkPick{ 11 });
        const auto layer = RouteEscape(pressed, text, modal, mode);
        const auto expected = !pressed ? EscapeLayer::kNone :
                              text     ? EscapeLayer::kText :
                              modal    ? EscapeLayer::kModal :
                                         EscapeLayer::kArmedMode;
        EXPECT_EQ(layer, expected);
        EXPECT_EQ(mode.Active(), expected != EscapeLayer::kArmedMode);
      }
    }
  }
  ArmedMode mode;
  EXPECT_EQ(RouteEscape(true, false, false, mode), EscapeLayer::kNone);
}

}  // namespace
}  // namespace lumice::gui
