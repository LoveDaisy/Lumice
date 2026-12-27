#include <gtest/gtest.h>

#include "support/preview_presentation.hpp"

namespace lumice::test {
namespace {

TEST(PreviewPresentation, UploadIdentityCannotMakeOldBlankOrWrongEpochPixelsNew) {
  PreviewSignature old_picture{}, changed{}, blank{};
  for (size_t i = 0; i < old_picture.size(); ++i) {
    old_picture[i] = (i % 3 == 0 ? 90 : 20) + (i / 3 % 32);
    changed[i] = (i % 3 == 1 ? 140 : 30) + (i / 3 % 32);
    blank[i] = 26;  // the application's clear colour
  }
  EXPECT_TRUE(IsNewPresentedPreview(8, 8, changed, changed, old_picture, 3));
  EXPECT_FALSE(IsNewPresentedPreview(8, 8, changed, old_picture, old_picture, 3));
  EXPECT_FALSE(IsNewPresentedPreview(7, 8, changed, changed, old_picture, 3));
  EXPECT_FALSE(IsNewPresentedPreview(8, 8, changed, blank, old_picture, 3));
  EXPECT_FALSE(IsNewPresentedPreview(8, 8, old_picture, old_picture, old_picture, 3));
  PreviewSignature coloured_clear{};
  for (size_t i = 0; i < coloured_clear.size(); ++i)
    coloured_clear[i] = i % 3 == 1 ? 140 : 20;
  EXPECT_FALSE(PreviewHasSignal(coloured_clear));
  EXPECT_FALSE(IsNewPresentedPreview(8, 8, coloured_clear, coloured_clear, old_picture, 3));
  auto weak_change = old_picture;
  for (auto& value : weak_change)
    value += 5;
  EXPECT_FALSE(IsNewPresentedPreview(8, 8, weak_change, weak_change, old_picture, 3));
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

PreviewSignature ShiftedPicture(double delta) {
  PreviewSignature picture{};
  for (size_t i = 0; i < picture.size(); ++i)
    picture[i] = (i % 3 == 0 ? 140 : 20) + (i / 3 % 32) + delta;
  return picture;
}

PreviewSubmission Submission(uint64_t epoch, uint64_t serial, double reference, double submitted) {
  PreviewSubmission frame;
  frame.epoch = epoch;
  frame.serial = serial;
  frame.draw_ms = 1;
  frame.swap_ms = 2;
  frame.expected = frame.drawn = ShiftedPicture(reference);
  frame.submitted = ShiftedPicture(submitted);
  return frame;
}

TEST(PreviewPresentation, DesktopNeedsBothReferenceAndActualSubmittedAgreement) {
  // Each draw can pass reference parity while its submitted pixels contradict the desktop.
  std::vector<PreviewSubmission> frames{ Submission(5, 50, 0, -4) };
  EXPECT_FALSE(AssociatePreview(frames, ShiftedPicture(1), 3, 4).pixels_match);
  frames[0].submitted = ShiftedPicture(-3);
  EXPECT_TRUE(AssociatePreview(frames, ShiftedPicture(1), 3, 4).pixels_match);
  frames[0] = Submission(5, 50, 6, 3);
  EXPECT_FALSE(AssociatePreview(frames, ShiftedPicture(1), 3, 4).pixels_match);
}

TEST(PreviewPresentation, EitherHistoricalWitnessObscuresEpochAndSerialEvenForInvalidDraws) {
  for (const bool reference_close : { false, true }) {
    for (const bool valid_draw : { false, true }) {
      for (const bool same_epoch : { false, true }) {
        std::vector<PreviewSubmission> frames{
          Submission(same_epoch ? 5 : 4, 40, reference_close ? 3 : 6, reference_close ? 6 : 3), Submission(5, 50, 0, 0)
        };
        if (!valid_draw)
          frames[0].drawn = ShiftedPicture(30);
        const auto result = AssociatePreview(frames, ShiftedPicture(1), 3, 4);
        EXPECT_EQ(result.matched, &frames[1]);
        EXPECT_EQ(result.pixels_match, same_epoch);
        EXPECT_EQ(result.epoch_ambiguous, !same_epoch);
        EXPECT_TRUE(result.serial_ambiguous);
        EXPECT_EQ(result.possible_sources.count({ same_epoch ? 5 : 4, 40 }), 1u);
        EXPECT_EQ(result.possible_sources.count({ 5, 50 }), 1u);
      }
    }
  }
  // The unchanged desktop from the reviewer's old/new submissions cannot claim epoch 5.
  std::vector<PreviewSubmission> frames{ Submission(4, 40, 6, 3), Submission(5, 50, 0, -4) };
  const auto before = AssociatePreview(frames, ShiftedPicture(1), 3, 4);
  frames.pop_back();
  const auto after = AssociatePreview(frames, ShiftedPicture(1), 3, 4);
  EXPECT_FALSE(before.pixels_match);
  EXPECT_FALSE(after.pixels_match);
}

TEST(PreviewPresentation, OverriddenUnswappedAndFutureSubmissionsCannotMatchOrObscure) {
  for (int excluded = 0; excluded < 4; ++excluded) {
    std::vector<PreviewSubmission> frames{ Submission(4, 40, 6, 3), Submission(5, 50, 0, 0) };
    if (excluded == 0)
      frames[0].overridden = true;
    else if (excluded == 1)
      frames[0].swap_ms = 0;
    else if (excluded == 2)
      frames[0].swap_ms = 4;
    else
      frames[0].draw_ms = 2.5;
    auto result = AssociatePreview(frames, ShiftedPicture(1), 3, 4);
    EXPECT_TRUE(result.pixels_match);
    EXPECT_FALSE(result.epoch_ambiguous);
    EXPECT_FALSE(result.serial_ambiguous);
    EXPECT_EQ(result.possible_sources.size(), 1u);
    frames.pop_back();
    result = AssociatePreview(frames, ShiftedPicture(1), 3, 4);
    EXPECT_FALSE(result.pixels_match);
    EXPECT_TRUE(result.possible_sources.empty());
  }
}

}  // namespace
}  // namespace lumice::test
