#include <gtest/gtest.h>

#include "support/preview_presentation.hpp"

namespace lumice::test {
namespace {

TEST(PreviewPresentation, UploadIdentityCannotMakeOldBlankOrWrongEpochPixelsNew) {
  PreviewSignature old_picture{}, changed{}, blank{};
  for (size_t i = 0; i < old_picture.size(); ++i) {
    old_picture[i] = i % 3 == 0 ? 90 : 20;
    changed[i] = i % 3 == 1 ? 140 : 30;
    blank[i] = 26;  // the application's clear colour
  }
  EXPECT_TRUE(IsNewPresentedPreview(8, 8, changed, changed, old_picture, 3));
  EXPECT_FALSE(IsNewPresentedPreview(8, 8, changed, old_picture, old_picture, 3));
  EXPECT_FALSE(IsNewPresentedPreview(7, 8, changed, changed, old_picture, 3));
  EXPECT_FALSE(IsNewPresentedPreview(8, 8, changed, blank, old_picture, 3));
  EXPECT_FALSE(IsNewPresentedPreview(8, 8, old_picture, old_picture, old_picture, 3));
  // A delayed display is rejected for every observation before the new pixels arrive.
  for (int i = 0; i < 20; ++i) {
    EXPECT_FALSE(IsNewPresentedPreview(8, 8, changed, old_picture, old_picture, 3));
  }
  EXPECT_TRUE(IsNewPresentedPreview(8, 8, changed, changed, old_picture, 3));
}

TEST(PreviewPresentation, SignaturePreservesSpatialChangeAndIgnoresAlphaAndIntegerDesktopScale) {
  std::vector<unsigned char> a(32 * 24 * 4), b(64 * 48 * 4);
  for (int y = 0; y < 48; ++y) {
    for (int x = 0; x < 64; ++x) {
      for (int c = 0; c < 4; ++c) {
        a[((y / 2) * 32 + x / 2) * 4 + c] = c == 3 ? 255 : (x / 2 + y / 2) * 3;
        b[(y * 64 + x) * 4 + c] = c == 3 ? 0 : (x / 2 + y / 2) * 3;
      }
    }
  }
  EXPECT_EQ(PreviewDistance(SignPreview(a, 32, 24), SignPreview(b, 64, 48)), 0);
  std::reverse(a.begin(), a.end());
  EXPECT_GT(PreviewDistance(SignPreview(a, 32, 24), SignPreview(b, 64, 48)), 8);
  EXPECT_FALSE(PreviewHasSignal(SignPreview({}, 0, 0)));
}

}  // namespace
}  // namespace lumice::test
