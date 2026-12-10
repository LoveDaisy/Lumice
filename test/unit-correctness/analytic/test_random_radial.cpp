#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "analytic/band_sum.hpp"
#include "analytic/random_radial.hpp"

namespace lumice::analytic {
namespace {
constexpr double kPi = 3.14159265358979323846;
CrystalShape Shape(double height = 1) {
  CrystalShape shape;
  shape.height = height;
  std::fill_n(shape.face_distance, 6, 1.0);
  return shape;
}
RandomRadialOptions Options() {
  RandomRadialOptions o;
  o.lattice_n = 3000;
  o.adaptive_lattice_n = 20000;
  o.adaptive_min_kept = 1000;
  o.bin_count = 64;
  o.include_chromatic_edges = false;
  return o;
}
const RandomRadialFeature* Feature(const RandomRadialResult& r, RandomRadialFeatureKind kind,
                                   OnsetSource source = OnsetSource::kInteriorMinimum) {
  for (const auto& f : r.features) {
    if (f.kind == kind && (kind != RandomRadialFeatureKind::kCriticalRing || f.onset_source == source)) {
      return &f;
    }
  }
  return nullptr;
}

TEST(RandomRadial, ClassicalHaloMinimaAndOwnWavelengthBinning) {
  for (const auto& faces : { std::vector<int>{ 3, 5 }, std::vector<int>{ 1, 3 } }) {
    [&] {
      PathIntrinsic path(Shape(), faces, 1.31), red(Shape(), faces, 1.307), blue(Shape(), faces, 1.317);
      const auto r = RandomRadial(path, { &red, &blue }, Options());
      EXPECT_FALSE(r.rank_zero);
      EXPECT_TRUE(r.boundary_complete);
      EXPECT_TRUE(r.has_optical_domain);
      EXPECT_TRUE(r.has_corridor_open);
      const auto* f = Feature(r, RandomRadialFeatureKind::kCriticalRing);
      ASSERT_NE(f, nullptr);
      EXPECT_EQ(f->onset_location, OnsetLocation::kInterior);
      EXPECT_EQ(f->onset_profile, OnsetProfile::kFiniteJump);
      EXPECT_TRUE(f->has_measure_limit);
      EXPECT_GT(f->measure_limit, 0);
      EXPECT_TRUE(f->corridor_open);
      EXPECT_TRUE(f->has_witness);
      const double wedge = faces[0] == 3 ? kPi / 3 : kPi / 2;
      const double expected = 2 * std::asin(1.31 * std::sin(wedge / 2)) - wedge;
      EXPECT_NEAR(f->delta_rad, expected, 1e-9);
      EXPECT_NEAR(r.optical_min_rad, expected, 1e-9);
      EXPECT_NEAR(r.corridor_min_rad, expected, 0.003);
      EXPECT_TRUE(f->has_chromatic_match);
      EXPECT_LT(f->delta_red_rad, f->delta_blue_rad);
      ASSERT_EQ(r.wavelength_bins.size(), 2u);
      // Each comparison's first lit bin follows its own minimum, not the main path's D(u).
      const auto first_lit = [&](size_t w) {
        for (size_t i = 0; i < r.bins.size(); ++i) {
          if (r.wavelength_bins[w][i].radiance > 0) {
            return i;
          }
        }
        return r.bins.size();
      };
      EXPECT_LT(first_lit(0), first_lit(1));
      for (const auto& b : r.bins) {
        EXPECT_TRUE(std::isfinite(b.radiance));
        if (b.has_witness) {
          const auto s = path.EvaluateU(b.witness_u.data());
          EXPECT_NEAR(s.a_p, b.witness_area, 1e-12);
          EXPECT_NEAR(s.t_p, b.witness_transmission, 1e-12);
          EXPECT_GE(s.d_value, b.delta_lo_rad);
          EXPECT_LE(s.d_value, b.delta_hi_rad);
          EXPECT_GT(b.effective_transmission, 0);
          EXPECT_LE(b.effective_transmission, 1);
        } else {
          EXPECT_TRUE(std::isnan(b.effective_transmission));
        }
      }
    }();
  }
}

TEST(RandomRadial, AntisolarPolesAndSlabRotationRing) {
  for (const auto& faces :
       { std::vector<int>{ 3, 1, 5, 7 }, std::vector<int>{ 3, 5, 1, 7 }, std::vector<int>{ 1, 3, 4, 2 } }) {
    [&] {
      SCOPED_TRACE(::testing::Message() << "entry=" << faces.front() << " exit=" << faces.back());
      PathIntrinsic path(Shape(), faces, 1.31);
      const auto r = RandomRadial(path, {}, Options());
      EXPECT_TRUE(r.boundary_complete);
      const bool pole = faces[0] == 3;
      const auto* f =
          Feature(r, pole ? RandomRadialFeatureKind::kPoleSingularity : RandomRadialFeatureKind::kCriticalRing,
                  OnsetSource::kSlabCircle);
      ASSERT_NE(f, nullptr);
      EXPECT_NEAR(f->delta_rad, pole ? kPi : 2 * kPi / 3, 1e-12);
      if (pole) {
        EXPECT_TRUE(f->corridor_open);
        EXPECT_TRUE(f->has_witness);
        ASSERT_FALSE(f->locus_u.empty());
        for (const auto& u : f->locus_u) {
          EXPECT_NEAR(path.EvaluateU(u.data()).d_value, f->delta_rad, 1e-12);
          EXPECT_GT(path.EvaluateAreaU(u.data()).value, path.corridor().Eps());
        }
        ASSERT_GE(r.bins.size(), 8u);
        EXPECT_GT(r.bins.back().radiance, 2 * r.bins[r.bins.size() - 8].radiance);
        EXPECT_TRUE(std::isfinite(r.bins.back().radiance));
      } else {
        EXPECT_EQ(f->onset_source, OnsetSource::kSlabCircle);
        EXPECT_EQ(f->onset_profile, OnsetProfile::kInverseSqrtDivergence);
        EXPECT_FALSE(f->corridor_open);
        EXPECT_FALSE(f->has_witness);
        EXPECT_TRUE(f->locus_u.empty());
        EXPECT_NEAR(r.optical_max_rad, 2 * kPi / 3, 1e-12);
        EXPECT_LT(r.corridor_max_rad, r.optical_max_rad);
      }
    }();
  }
}

TEST(RandomRadial, BlueTirEdgeKeepsRawChromaticMetrics) {
  const std::vector<int> faces{ 3, 1, 6 };
  PathIntrinsic path(Shape(), faces, 1.31), red(Shape(), faces, 1.307), blue(Shape(), faces, 1.317);
  auto options = Options();
  options.include_chromatic_edges = true;
  const auto r = RandomRadial(path, { &red, &blue }, options);
  const auto* f = Feature(r, RandomRadialFeatureKind::kChromaticEdgeRing);
  ASSERT_NE(f, nullptr);
  EXPECT_EQ(f->color, ChromaticColor::kBlue);
  EXPECT_EQ(f->source_kind, ChromaticFeatureKind::kEdge);
  EXPECT_NEAR(f->delta_blue_rad, 2 * std::asin(std::sqrt(1.317 * 1.317 - 1)), 0.002);
  EXPECT_GT(f->shift_rad, 0);
  EXPECT_LT(f->spread_rad, 1e-8);
  EXPECT_GT(f->contrast, 0);
  EXPECT_GT(f->lit_fraction, 0);
  EXPECT_TRUE(r.chromatic_complete);
}

TEST(RandomRadial, RankZeroMassAndZeroWidthBins) {
  for (const auto& faces : { std::vector<int>{ 1, 2 }, std::vector<int>{ 3, 6 } }) {
    [&] {
      SCOPED_TRACE(::testing::Message() << "entry=" << faces.front() << " exit=" << faces.back());
      PathIntrinsic path(Shape(), faces, 1.31);
      const auto r = RandomRadial(path, {}, Options());
      EXPECT_TRUE(r.rank_zero);
      EXPECT_DOUBLE_EQ(r.optical_min_rad, 0);
      EXPECT_DOUBLE_EQ(r.optical_max_rad, 0);
      const auto* f = Feature(r, RandomRadialFeatureKind::kPointMass);
      ASSERT_NE(f, nullptr);
      EXPECT_DOUBLE_EQ(f->delta_rad, 0);
      EXPECT_GT(f->mass, 0);
      EXPECT_TRUE(f->has_witness);
      // Independent existing point-mass estimator, same deterministic Haar quadrature.
      const auto& field = path.field();
      const double incident[3]{ 0, 0, 1 };
      const auto band = BandSum(field.table(), field.polygons(), field.slots(), field.SlotCount(), 1.31, incident,
                                r.lattice_used, {}, PoseDensity(PoseDensitySpec{}));
      // BandSum uses the antipodal store rather than the plain Fibonacci set. These
      // two finite Haar quadratures differ slightly even for a scalar total mass.
      EXPECT_NEAR(f->mass, band.m, 0.001 * f->mass);
      ASSERT_FALSE(r.bins.empty());
      EXPECT_TRUE(std::isnan(r.bins[0].radiance));
    }();
  }
}

TEST(RandomRadial, ThinPlateClosedOnsetAndAdaptiveCoverage) {
  // Multiple basal/side bounces have an optical slab circle even when the thin
  // crystal's finite corridor cannot realize it. The lattice range is not D_P's range.
  PathIntrinsic path(Shape(0.01), { 1, 3, 4, 2 }, 1.31);
  const auto r = RandomRadial(path, {}, Options());
  const auto* f = Feature(r, RandomRadialFeatureKind::kCriticalRing, OnsetSource::kSlabCircle);
  ASSERT_NE(f, nullptr);
  EXPECT_FALSE(f->corridor_open);
  EXPECT_TRUE(r.adaptive_refined);
  EXPECT_EQ(r.lattice_used, Options().adaptive_lattice_n);
  EXPECT_TRUE(r.has_corridor_open);
  EXPECT_GT(r.corridor_min_rad, r.optical_min_rad);
  EXPECT_NEAR(r.optical_max_rad, 2 * kPi / 3, 1e-12);
  EXPECT_LT(r.corridor_max_rad, r.optical_max_rad);
}

TEST(RandomRadial, ExactZoneNormalizationMatchesIndependentBandSum) {
  PathIntrinsic path(Shape(), { 3, 5 }, 1.31);
  auto options = Options();
  options.lattice_n = 20000;
  options.adaptive_lattice_n = 20000;
  const auto r = RandomRadial(path, {}, options);
  const auto& field = path.field();
  // Same independently built events as BandSum, not a re-sum of the radial output.
  // The original estimator normalizes by sin(centre)*width: convert that narrow-band
  // approximation to the exact spherical zone before comparing mathematical units.
  const double incident[3]{ 0, 0, 1 };
  for (size_t i : { size_t{ 1 }, size_t{ 5 }, size_t{ 15 } }) {
    [&] {
      const auto& b = r.bins[i];
      const auto dir = [](double d, double az, double* v) {
        v[0] = std::sin(d) * std::cos(az);
        v[1] = std::sin(d) * std::sin(az);
        v[2] = std::cos(d);
      };
      double centre[3], corners[12];
      dir(b.delta_center_rad, 0, centre);
      dir(b.delta_lo_rad, -0.01, corners);
      dir(b.delta_hi_rad, -0.01, corners + 3);
      dir(b.delta_hi_rad, 0.01, corners + 6);
      dir(b.delta_lo_rad, 0.01, corners + 9);
      const double omega = 2 * kPi * (std::cos(b.delta_lo_rad) - std::cos(b.delta_hi_rad));
      const PixelTable pixels{ 1, centre, corners, &omega };
      const auto band = BandSum(field.table(), field.polygons(), field.slots(), field.SlotCount(), 1.31, incident,
                                r.lattice_used, pixels, PoseDensity(PoseDensitySpec{}));
      ASSERT_EQ(band.pixels.size(), 1u);
      const double exact =
          band.pixels[0].value * 2 * kPi * std::sin(b.delta_center_rad) * (b.delta_hi_rad - b.delta_lo_rad) / omega;
      EXPECT_GT(exact, 0);
      // Independent antipodal/plain finite lattices: this is a quadrature comparison,
      // not bit parity. At least hundreds of samples contribute to these broad rings.
      EXPECT_NEAR(b.radiance, exact, 0.06 * exact);
    }();
  }
}

TEST(RandomRadial, Slab120CircleIsBasalGrazingWithZeroEntryMeasure) {
  // Independent of RandomRadial and its witness selection. Two side reflections
  // rotate around z; their 120-degree critical circle is horizontal. Basal entry
  // has exactly zero incident projected area there, for ANY crystal height.
  for (double height : { 0.01, 1.0, 10.0 }) {
    [&] {
      FaceNormalTable normals;
      FacePolygonTable polygons;
      ASSERT_EQ(BuildFaceNormals(Shape(height), &normals, &polygons), Status::kOk);
      const int faces[]{ 1, 3, 4, 2 };
      int slots[4];
      ASSERT_EQ(ResolveFaceSequence(normals, faces, 4, slots), Status::kOk);
      const auto fold = BuildFoldScreen(normals, slots, 4);
      EXPECT_TRUE(fold.degenerate);
      EXPECT_NEAR(fold.fold_matrix[8], 1, 1e-15);
      EXPECT_NEAR(fold.fold_matrix[0] + fold.fold_matrix[4] + fold.fold_matrix[8], 0, 1e-14);
      EXPECT_NEAR(std::abs(fold.axis[2]), 1, 1e-15);
      Corridor corridor(normals, polygons, slots, 4);
      for (int i = 0; i < 16; ++i) {
        const double u[]{ std::cos(2 * kPi * i / 16), std::sin(2 * kPi * i / 16), 0 };
        const double incident[]{ -u[0], -u[1], -u[2] };
        const double cos_entry = so3::Dot3(u, normals.normal[slots[0]]);
        EXPECT_DOUBLE_EQ(cos_entry, 0);
        const auto area = corridor.Evaluate(incident, 1.31);
        EXPECT_DOUBLE_EQ(area.value, 0);
        EXPECT_EQ(area.status, EntryMeasureStatus::kEntryBackface);
      }
    }();
  }
}

TEST(RandomRadial, StopAndInvalidOptionsAreExplicit) {
  PathIntrinsic path(Shape(), { 3, 5 }, 1.31);
  StopToken token;
  token.RequestCancel();
  DiscoveryStop stop;
  stop.token = &token;
  const auto r = RandomRadial(path, {}, Options(), &stop);
  EXPECT_TRUE(r.stop_requested);
  EXPECT_EQ(r.lattice_used, 0);
  EXPECT_TRUE(r.bins.empty());
  EXPECT_TRUE(r.features.empty());
  auto options = Options();
  options.bin_count = 0;
  EXPECT_THROW(RandomRadial(path, {}, options), std::invalid_argument);
  EXPECT_THROW(RandomRadial(path, { nullptr }, Options()), std::invalid_argument);
}
}  // namespace
}  // namespace lumice::analytic
