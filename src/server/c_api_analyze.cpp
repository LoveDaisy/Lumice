#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

#include "analytic/band_sum.hpp"
#include "analytic/caustic_continuation.hpp"
#include "analytic/curve_profile.hpp"
#include "analytic/dp_critical.hpp"
#include "analytic/lamp_outline.hpp"
#include "analytic/random_radial.hpp"
#include "analytic/sky_blur_field.hpp"
#include "include/lumice_analyze.h"

namespace a = lumice::analytic;

static_assert(a::kMaxFaceCount == LUMICE_ANALYZE_MAX_FACES, "Analyze ABI face capacity must match the kernel");

static_assert(static_cast<int>(a::LampLineKind::kFold) == LUMICE_ANALYZE_LAMP_FOLD &&
                  static_cast<int>(a::LampLineKind::kCorridorWall) == LUMICE_ANALYZE_LAMP_CORRIDOR_WALL &&
                  static_cast<int>(a::LampLineKind::kInternalTir) == LUMICE_ANALYZE_LAMP_INTERNAL_TIR &&
                  static_cast<int>(a::LampLineKind::kEntryGrazing) == LUMICE_ANALYZE_LAMP_ENTRY_GRAZING &&
                  static_cast<int>(a::LampLineKind::kExitGrazing) == LUMICE_ANALYZE_LAMP_EXIT_GRAZING &&
                  static_cast<int>(a::LampLineKind::kCorner) == LUMICE_ANALYZE_LAMP_CORNER,
              "Lamp line kinds are passed through as they are");

struct LUMICE_AnalyzeControl_ {
  a::StopToken token;
};

struct LUMICE_AnalyzePath_ {
  a::CrystalShape shape;
  a::FaceNormalTable normals;
  a::FacePolygonTable polygons;
  std::vector<int> slots;
  a::PathIntrinsic value;

  LUMICE_AnalyzePath_(const a::CrystalShape& crystal, const std::vector<int>& faces, double index)
      : shape(crystal), slots(faces.size()), value(crystal, faces, index) {
    if (a::BuildFaceNormals(shape, &normals, &polygons) != a::Status::kOk ||
        a::ResolveFaceSequence(normals, faces.data(), static_cast<int>(faces.size()), slots.data()) != a::Status::kOk) {
      throw std::invalid_argument("invalid crystal/path");
    }
  }
};
struct LUMICE_AnalyzeDensity_ {
  lumice::AxisDistribution law;
  a::AxisPoseDensity value;
  explicit LUMICE_AnalyzeDensity_(const lumice::AxisDistribution& input) : law(input), value(input) {}
};

namespace {
template <class F>
LUMICE_ErrorCode Guard(F&& call) noexcept {
  try {
    call();
    return LUMICE_OK;
  } catch (const std::invalid_argument&) {
    return LUMICE_ERR_INVALID_VALUE;
  } catch (...) {
    return LUMICE_ERR_UNKNOWN;
  }
}
template <class T>
void Clear(T* out) {
  if (out) {
    *out = {};
  }
}
template <class T>
void Destroy(T** slot) {
  if (slot) {
    std::unique_ptr<T> owned(std::exchange(*slot, nullptr));
  }
}
template <class T>
const T* Data(const std::vector<T>& values) {
  return values.empty() ? nullptr : values.data();
}
int Count(size_t n) {
  if (n > static_cast<size_t>(std::numeric_limits<int>::max())) {
    throw std::length_error("C array count overflow");
  }
  return static_cast<int>(n);
}
template <class T, size_t N>
void Copy(const T (&from)[N], T (&to)[N]) {
  std::copy_n(from, N, to);
}
template <size_t N>
void Copy(const std::array<double, N>& from, double (&to)[N]) {
  std::copy_n(from.begin(), N, to);
}
a::CrystalShape Shape(const LUMICE_AnalyzeCrystal& c) {
  if (c.kind < 0 || c.kind > 1) {
    throw std::invalid_argument("crystal kind");
  }
  a::CrystalShape s;
  s.kind = c.kind == 0 ? a::CrystalShapeKind::kPrism : a::CrystalShapeKind::kPyramid;
  s.height = c.height;
  Copy(c.face_distance, s.face_distance);
  s.upper_h = c.upper_h;
  s.lower_h = c.lower_h;
  s.upper_wedge_deg = c.upper_wedge_deg;
  s.lower_wedge_deg = c.lower_wedge_deg;
  return s;
}
bool SameShape(const LUMICE_AnalyzePath& x, const LUMICE_AnalyzePath& y) {
  const auto& p = x.shape;
  const auto& q = y.shape;
  return p.kind == q.kind && p.height == q.height && p.upper_h == q.upper_h && p.lower_h == q.lower_h &&
         p.upper_wedge_deg == q.upper_wedge_deg && p.lower_wedge_deg == q.lower_wedge_deg &&
         std::equal(std::begin(p.face_distance), std::end(p.face_distance), q.face_distance) &&
         x.value.faces() == y.value.faces();
}
std::vector<const a::PathIntrinsic*> Wavelengths(const LUMICE_AnalyzePath& path,
                                                 const LUMICE_AnalyzePath* const* wavelengths, int count) {
  std::vector<const a::PathIntrinsic*> result;
  for (int i = 0; i < count; ++i) {
    if (!wavelengths[i] || !SameShape(path, *wavelengths[i])) {
      throw std::invalid_argument("wavelength context");
    }
    result.push_back(&wavelengths[i]->value);
  }
  return result;
}
a::PoseManifold Manifold(const LUMICE_AnalyzeManifold& c) {
  a::PoseManifold m;
  for (int i = 0; i < 3; ++i) {
    const auto& ax = c.axes[i];
    if ((ax.free_axis != 0 && ax.free_axis != 1) || (ax.periodic != 0 && ax.periodic != 1)) {
      throw std::invalid_argument("axis flags");
    }
    m.axes[i] = ax.free_axis ? a::PoseAxis::FreeRad(ax.min_val, ax.max_val, ax.periodic != 0) :
                               a::PoseAxis::PinnedRad(ax.value);
  }
  if (!m.IsValid()) {
    throw std::invalid_argument("manifold");
  }
  return m;
}
LUMICE_AnalyzeCoverage Wire(const a::CurveCoverage& x) {
  return { x.seed_grid_n, x.closed, x.budget_truncated, x.unresolved_singularities, x.failed_seeds };
}
LUMICE_AnalyzeArea Wire(const a::EntryMeasure& x) {
  return { x.value, x.area_perp_internal, static_cast<int>(x.status) };
}
LUMICE_AnalyzeCollapsedSummary Wire(const a::CollapsedFiberSummary& x) {
  return { x.available,       x.corridor_open, x.witness_open,  x.is_plateau,   x.budget_truncated,
           x.open_lobe_count, x.evaluations,   x.integral,      x.average,      x.weighted_integral,
           x.line_density,    x.density_flags, x.area_integral, x.area_average, x.effective_transmission };
}
LUMICE_AnalyzeDensityValue Wire(const a::AxisDensityValue& x) {
  return { x.value, x.flags };
}
LUMICE_AnalyzeNode Wire(const a::PoseCurveNode& x) {
  LUMICE_AnalyzeNode y{};
  Copy(x.param, y.param);
  Copy(x.pose, y.pose);
  Copy(x.u, y.u);
  Copy(x.sky, y.sky);
  Copy(x.tangent, y.tangent);
  y.sky_speed = x.sky_speed;
  y.sigma1 = x.sigma1;
  y.sigma2 = x.sigma2;
  y.arclength = x.arclength;
  return y;
}
a::PoseCurveNode Native(const LUMICE_AnalyzeNode& x) {
  a::PoseCurveNode y;
  Copy(x.param, y.param);
  Copy(x.pose, y.pose);
  Copy(x.u, y.u);
  Copy(x.sky, y.sky);
  Copy(x.tangent, y.tangent);
  y.sky_speed = x.sky_speed;
  y.sigma1 = x.sigma1;
  y.sigma2 = x.sigma2;
  y.arclength = x.arclength;
  return y;
}
bool CurveKind(int kind) {
  return kind >= 0 && kind <= 3;
}
LUMICE_AnalyzeChromaticPoint Wire(const a::ProfileChromaticPoint& x) {
  return { static_cast<int>(x.status), Wire(x.node), x.correction_rad, x.travelled_rad, x.iterations };
}
struct CurveSnapshot {
  std::vector<LUMICE_AnalyzeNode> nodes;
  std::vector<LUMICE_AnalyzeSegment> segments;
  std::vector<LUMICE_AnalyzeEvent> events;
  LUMICE_AnalyzeCurve view{};
  explicit CurveSnapshot(const a::PoseCurve& curve) {
    for (const auto& node : curve.nodes) {
      nodes.push_back(Wire(node));
    }
    for (const auto& seg : curve.segments) {
      segments.push_back({ seg.start_idx, seg.end_idx, static_cast<int>(seg.kind), seg.corridor_open });
    }
    for (const auto& event : curve.events) {
      LUMICE_AnalyzeEvent e{};
      e.kind = static_cast<int>(event.kind);
      e.arclength = event.arclength;
      Copy(event.param, e.param);
      Copy(event.pose, e.pose);
      Copy(event.sky, e.sky);
      e.detail_index = event.detail_index;
      events.push_back(e);
    }
    view = { static_cast<int>(curve.kind), Data(nodes),  Count(nodes.size()),  Data(segments),
             Count(segments.size()),       Data(events), Count(events.size()), Wire(curve.coverage) };
  }
};
struct OpticsSnapshot {
  std::vector<LUMICE_AnalyzeInterface> interfaces;
  LUMICE_AnalyzeOptics view{};
  explicit OpticsSnapshot(const a::ProfileOptics& x) {
    for (const auto& face : x.interfaces) {
      interfaces.push_back({ face.incidence, face.discriminant, face.factor, face.reached, face.factor_available,
                             static_cast<int>(face.tir) });
    }
    view = { x.refractive_index, x.valid,          x.grazing_accuracy_note, x.transmission,
             Wire(x.area),       Data(interfaces), Count(interfaces.size()) };
  }
};
LUMICE_AnalyzeBoundaryCoverage Wire(const a::BoundaryCoverage& x) {
  return { x.grid_n,           x.evaluations,        x.corridor_evaluations, x.unresolved_cells,
           x.degenerate_cells, x.failed_projections, x.globally_complete };
}
struct BoundarySnapshot {
  std::vector<LUMICE_AnalyzeBoundaryNode> nodes;
  LUMICE_AnalyzeBoundaryArc view{};
  BoundarySnapshot(const a::BoundaryArc& arc, int piece_index) {
    for (const auto& n : arc.nodes) {
      LUMICE_AnalyzeBoundaryNode v{};
      v.geometry = Wire(n.geometry);
      Copy(n.q, v.q);
      v.residual = n.residual;
      v.corridor_margin = n.corridor_margin;
      Copy(n.positive_q, v.positive_q);
      v.regular = n.regular;
      v.side_probe_rad = n.side_probe_rad;
      Copy(n.side_values, v.side_values);
      Copy(n.positive_sky, v.positive_sky);
      Copy(n.sky_tangent, v.sky_tangent);
      v.sky_jacobian = n.sky_jacobian;
      nodes.push_back(v);
    }
    view = { piece_index, static_cast<int>(arc.kind),
             arc.step,    arc.face,
             arc.branch,  { static_cast<int>(arc.ends[0]), static_cast<int>(arc.ends[1]) },
             Data(nodes), Count(nodes.size()) };
  }
};
struct LampLineSnapshot {
  std::vector<LUMICE_AnalyzeLampNode> nodes;
  LUMICE_AnalyzeLampLine view{};
  explicit LampLineSnapshot(const a::LampLine& line) {
    for (const auto& n : line.nodes) {
      LUMICE_AnalyzeLampNode v{};
      Copy(n.sky, v.sky);
      v.distance = n.distance;
      Copy(n.u, v.u);
      Copy(n.pose, v.pose);
      nodes.push_back(v);
    }
    view = { static_cast<int>(line.kind), line.step, line.face, Data(nodes), Count(nodes.size()) };
  }
};
struct ProfileNodeSnapshot {
  OpticsSnapshot main;
  std::vector<OpticsSnapshot> wavelengths;
  std::vector<LUMICE_AnalyzeOptics> views;
  LUMICE_AnalyzeProfileNode view{};
  explicit ProfileNodeSnapshot(const a::CurveProfileNode& x) : main(x.main) {
    for (const auto& w : x.wavelengths) {
      wavelengths.emplace_back(w);
    }
    for (const auto& w : wavelengths) {
      views.push_back(w.view);
    }
    const auto& g = x.geometry;
    LUMICE_AnalyzeGeometry geometry{ static_cast<int>(g.status),
                                     g.inverse_normal_jacobian,
                                     g.lateral_beta,
                                     g.fold_concentration,
                                     g.sigma1,
                                     g.sigma2,
                                     {},
                                     {} };
    Copy(g.kernel, geometry.kernel);
    Copy(g.sky_normal, geometry.sky_normal);
    view = { x.context_valid, Wire(x.rho), Wire(x.log_rho), main.view, Data(views), Count(views.size()), geometry };
  }
};
}  // namespace

struct LUMICE_AnalyzeResult_ {
  enum class Kind {
    kBoundary,
    kKinks,
    kTrace,
    kProfile,
    kFiber,
    kCritical,
    kBandSum,
    kSpectralTir,
    kCollapsedFiber,
    kRandomRadial,
    kBoundaryTrace,
    kTirProfile,
    kLampOutline
  };
  LUMICE_AnalyzeLampOutline lamp_info{};
  std::vector<LampLineSnapshot> lamp_lines;
  a::BoundaryTrace boundary_trace;
  std::unique_ptr<LUMICE_AnalyzePath> boundary_path;
  a::PoseManifold boundary_manifold;
  std::array<double, 3> boundary_sun{};
  LUMICE_AnalyzeBoundaryTrace boundary_info{};
  std::vector<BoundarySnapshot> boundary_arcs;
  a::TirProfile tir_profile;
  std::vector<OpticsSnapshot> tir_optics;
  std::vector<LUMICE_AnalyzeTirProfileNode> tir_nodes;
  int tir_piece_index = -1;
  a::RandomRadialResult radial;
  std::vector<LUMICE_AnalyzeRandomRadialBin> radial_bins;
  std::vector<LUMICE_AnalyzeRandomRadialWavelengthBin> radial_wavelength_bins;
  std::vector<LUMICE_AnalyzeRandomRadialFeature> radial_features;
  std::vector<std::vector<double>> radial_loci;
  LUMICE_AnalyzeRandomRadial radial_view{};
  a::SpectralTirResult spectral_tir;
  std::vector<LUMICE_AnalyzeSpectralTirEvent> spectral_events;
  a::CollapsedFiber collapsed;
  std::unique_ptr<a::PathIntrinsic> collapsed_path;
  std::unique_ptr<a::AxisPoseDensity> collapsed_density;
  a::PoseManifold collapsed_manifold;
  std::array<double, 3> collapsed_sun{}, collapsed_fallback_sky{};
  std::vector<a::PathIntrinsic> collapsed_wavelengths;
  mutable std::mutex collapsed_mutex;  // also serializes owned paths' corridor scratch
  using CollapsedSnapshot = std::pair<a::PoseCurveNode, ProfileNodeSnapshot>;
  mutable std::vector<std::unique_ptr<CollapsedSnapshot>> collapsed_profiles;
  std::vector<LUMICE_AnalyzeCollapsedSummary> spectral_summaries;
  std::vector<double> collapsed_intervals;
  std::vector<double> brightness;
  LUMICE_AnalyzeBandMap band_view{};
  a::DpCriticalResult critical;
  std::vector<LUMICE_AnalyzeCriticalPoint> critical_points;
  LUMICE_AnalyzeCriticalPoints critical_view{};
  Kind kind;
  a::IntrinsicBoundary boundary;
  std::vector<a::KinkCurve> kinks;
  a::CausticTraceResult trace;
  a::CurveProfile profile;
  LUMICE_AnalyzeFiberInfo fiber{};
  std::vector<LUMICE_AnalyzeFiberBranch> branches;
  std::vector<CurveSnapshot> curves;
  std::vector<ProfileNodeSnapshot> profile_nodes;
  std::vector<LUMICE_AnalyzeProfileNode> profile_views;
  std::vector<LUMICE_AnalyzeBoundaryPiece> pieces;
  std::vector<LUMICE_AnalyzeCorner> corners;
  std::vector<LUMICE_AnalyzeExtremum> extrema;
  LUMICE_AnalyzeBoundary boundary_view{};
  std::vector<std::vector<LUMICE_AnalyzeKinkArc>> arcs;
  std::vector<LUMICE_AnalyzeKink> kink_views;

  explicit LUMICE_AnalyzeResult_(Kind k) : kind(k) {}
  // Views borrow only owned storage. Lazy collapsed profiles publish once under their mutex;
  // no published snapshot is ever changed or relocated.
  void DoSnapshot() {
    if (kind == Kind::kBoundaryTrace || kind == Kind::kTirProfile) {
      for (size_t i = 0; i < boundary_trace.arcs.size(); ++i) {
        boundary_arcs.emplace_back(boundary_trace.arcs[i], kind == Kind::kTirProfile ? tir_piece_index : Count(i));
      }
      if (kind == Kind::kBoundaryTrace) {
        int axes[3];
        boundary_manifold.FreeAxes(axes);
        boundary_info.status = static_cast<int>(boundary_trace.status);
        boundary_info.piece_count = Count(boundary_arcs.size());
        boundary_info.free_axes[0] = axes[0];
        boundary_info.free_axes[1] = axes[1];
        boundary_info.coverage = Wire(boundary_trace.coverage);
      } else {
        for (const auto& node : tir_profile.nodes) {
          tir_optics.emplace_back(node.main);
        }
        for (size_t i = 0; i < tir_profile.nodes.size(); ++i) {
          const auto& n = tir_profile.nodes[i];
          const int status =
              n.geometry.status == a::ProfileGeometryStatus::kAvailable  ? LUMICE_ANALYZE_SHEET_AVAILABLE :
              n.geometry.status == a::ProfileGeometryStatus::kDegenerate ? LUMICE_ANALYZE_SHEET_DEGENERATE :
                                                                           LUMICE_ANALYZE_SHEET_UNAVAILABLE;
          tir_nodes.push_back({ Count(i), n.context_valid, Wire(n.rho), Wire(n.log_rho), tir_optics[i].view, status,
                                boundary_trace.arcs.front().nodes[i].sky_jacobian,
                                n.geometry.inverse_normal_jacobian });
        }
      }
    }
    if (kind == Kind::kRandomRadial) {
      for (const auto& b : radial.bins) {
        LUMICE_AnalyzeRandomRadialBin v{ b.delta_lo_rad, b.delta_hi_rad,        b.delta_center_rad,
                                         b.radiance,     b.mean_area,           b.effective_transmission,
                                         b.sample_count, b.has_witness,         {},
                                         b.witness_area, b.witness_transmission };
        Copy(b.witness_u, v.witness_u);
        radial_bins.push_back(v);
      }
      for (const auto& wavelength : radial.wavelength_bins) {
        for (const auto& b : wavelength) {
          radial_wavelength_bins.push_back({ b.radiance, b.effective_transmission });
        }
      }
      radial_loci.resize(radial.features.size());
      for (size_t i = 0; i < radial.features.size(); ++i) {
        const auto& f = radial.features[i];
        auto& locus = radial_loci[i];
        for (const auto& u : f.locus_u) {
          locus.insert(locus.end(), u.begin(), u.end());
        }
        LUMICE_AnalyzeRandomRadialFeature v{};
        v.kind = static_cast<int>(f.kind);
        v.delta_rad = f.delta_rad;
        v.onset_location = static_cast<int>(f.onset_location);
        v.onset_source = static_cast<int>(f.onset_source);
        v.onset_profile = static_cast<int>(f.onset_profile);
        v.gradient_norm = f.gradient_norm;
        v.has_measure_limit = f.has_measure_limit;
        v.measure_limit = f.measure_limit;
        v.multiplicity = f.multiplicity;
        v.corridor_open = f.corridor_open;
        v.has_witness = f.has_witness;
        Copy(f.witness_u, v.witness_u);
        v.witness_area = f.witness_area;
        v.witness_transmission = f.witness_transmission;
        v.locus_u = Data(locus);
        v.locus_count = Count(f.locus_u.size());
        v.mass = f.mass;
        v.has_chromatic_match = f.has_chromatic_match;
        v.delta_red_rad = f.delta_red_rad;
        v.delta_blue_rad = f.delta_blue_rad;
        v.shift_rad = f.shift_rad;
        v.spread_rad = f.spread_rad;
        v.contrast = f.contrast;
        v.lit_fraction = f.lit_fraction;
        v.color = static_cast<int>(f.color);
        v.source_kind = static_cast<int>(f.source_kind);
        v.visible_by_default_snapshot = f.visible_by_default_snapshot;
        radial_features.push_back(v);
      }
      radial_view = { radial.rank_zero,
                      radial.has_optical_domain,
                      radial.has_corridor_open,
                      radial.optical_min_rad,
                      radial.optical_max_rad,
                      radial.corridor_min_rad,
                      radial.corridor_max_rad,
                      radial.domain_min_rad,
                      radial.domain_max_rad,
                      radial.lattice_used,
                      radial.optical_samples,
                      radial.kept_samples,
                      radial.adaptive_refined,
                      radial.boundary_complete,
                      radial.chromatic_complete,
                      radial.stop_requested,
                      Data(radial_bins),
                      Count(radial_bins.size()),
                      Data(radial_wavelength_bins),
                      Count(radial.wavelength_bins.size()),
                      Data(radial_features),
                      Count(radial_features.size()) };
    }
    if (kind == Kind::kBandSum) {
      band_view.brightness = Data(brightness);
      band_view.pixel_count = Count(brightness.size());
    }
    if (kind == Kind::kCritical) {
      for (const auto& point : critical.points) {
        LUMICE_AnalyzeCriticalPoint wire{};
        Copy(point.u, wire.u);
        wire.value = point.value;
        Copy(point.eigenvalues, wire.eigenvalues);
        wire.gradient_norm = point.gradient_norm;
        wire.relative_threshold = point.relative_threshold;
        wire.kind = static_cast<int>(point.kind);
        wire.singularity = static_cast<int>(point.singularity);
        critical_points.push_back(wire);
      }
      critical_view = { static_cast<int>(critical.status),
                        Data(critical_points),
                        Count(critical_points.size()),
                        critical.seeds_planned,
                        critical.seeds_attempted,
                        critical.converged_seeds,
                        critical.failed_seeds,
                        critical.exterior_seeds,
                        critical.nonfinite_jets,
                        critical.evaluations,
                        critical.coverage_certified,
                        critical.constant_field,
                        critical.constant_value };
    }
    if (kind == Kind::kBoundary) {
      for (const auto& p : boundary.record.pieces) {
        LUMICE_AnalyzeBoundaryPiece v{ p.margin,
                                       p.great_circle,
                                       {},
                                       Data(p.points),
                                       Data(p.values),
                                       Count(p.values.size()),
                                       Data(p.coincident),
                                       Count(p.coincident.size()) };
        Copy(p.circle_normal, v.circle_normal);
        pieces.push_back(v);
      }
      for (const auto& c : boundary.record.corners) {
        LUMICE_AnalyzeCorner v{};
        Copy(c.position, v.position);
        v.value = c.value;
        v.residual = c.residual;
        v.incoming = c.incoming;
        v.outgoing = c.outgoing;
        v.margins = Data(c.margins);
        v.tangent = Data(c.tangent);
        v.transversal = Data(c.transversal);
        v.coincident = Data(c.coincident);
        v.margin_count = Count(c.margins.size());
        v.tangent_count = Count(c.tangent.size());
        v.transversal_count = Count(c.transversal.size());
        v.coincident_count = Count(c.coincident.size());
        corners.push_back(v);
      }
      for (const auto& e : boundary.result.loop.critical_points) {
        LUMICE_AnalyzeExtremum v{};
        Copy(e.position, v.position);
        v.value = e.value;
        v.kind = static_cast<int>(e.kind);
        v.strict = e.strict;
        v.corner = e.corner;
        extrema.push_back(v);
      }
      boundary_view = { static_cast<int>(boundary.result.status),
                        boundary.result.message.c_str(),
                        Data(pieces),
                        Count(pieces.size()),
                        Data(corners),
                        Count(corners.size()),
                        Data(extrema),
                        Count(extrema.size()),
                        {},
                        boundary.result.loop.has_plateau,
                        boundary.result.loop.plateau_value };
      Copy(boundary.result.loop.first_point, boundary_view.first_point);
    }
    if (kind == Kind::kKinks) {
      arcs.resize(kinks.size());
      for (size_t i = 0; i < kinks.size(); ++i) {
        const auto& k = kinks[i];
        for (const auto& arc : k.arcs) {
          arcs[i].push_back({ Data(arc.points),
                              Data(arc.values),
                              Count(arc.values.size()),
                              arc.closed,
                              { arc.end_gates[0], arc.end_gates[1] } });
        }
        LUMICE_AnalyzeKink v{ k.step,         k.margin,
                              k.index,        static_cast<int>(k.coverage),
                              k.has_normal,   {},
                              Data(arcs[i]),  Count(arcs[i].size()),
                              k.failed_seeds, static_cast<int>(k.status),
                              k.note.c_str() };
        Copy(k.normal, v.normal);
        kink_views.push_back(v);
      }
    }
    for (const auto& event : spectral_tir.events) {
      spectral_events.push_back({ Wire(event.node), event.internal_step_index, event.face_id, event.wavelength_index,
                                  event.refractive_index, static_cast<int>(event.transition_direction),
                                  static_cast<int>(event.attribution) });
    }
    for (const auto& summary : collapsed.wavelengths) {
      spectral_summaries.push_back(Wire(summary));
    }
    for (const auto& interval : collapsed.open_intervals) {
      collapsed_intervals.insert(collapsed_intervals.end(), interval.begin(), interval.end());
    }
    collapsed_profiles.resize(collapsed.samples.size());
    for (const auto& curve : trace.curves) {
      curves.emplace_back(curve);
    }
    for (const auto& node : profile.nodes) {
      profile_nodes.emplace_back(node);
    }
    for (const auto& node : profile_nodes) {
      profile_views.push_back(node.view);
    }
  }
};

namespace {
bool HasCurves(const LUMICE_AnalyzeResult* result) {
  return result &&
         (result->kind == LUMICE_AnalyzeResult::Kind::kTrace || result->kind == LUMICE_AnalyzeResult::Kind::kFiber);
}
bool HasCurve(const LUMICE_AnalyzeResult* result, int index) {
  return HasCurves(result) && index >= 0 && static_cast<size_t>(index) < result->trace.curves.size();
}
void Publish(std::unique_ptr<LUMICE_AnalyzeResult> result, LUMICE_AnalyzeResult** out) {
  result->DoSnapshot();
  *out = result.release();
}
#define FAMILY_FIELDS(X) \
  X(scan_samples)        \
  X(max_step)            \
  X(min_step)            \
  X(max_turning_angle)   \
  X(speed_tol)           \
  X(stationary_tol)      \
  X(bisection_iters)     \
  X(max_nodes_per_branch)
#define CAUSTIC_FIELDS(X)  \
  X(seed_grid_n)           \
  X(rank_tol)              \
  X(residual_tol)          \
  X(grad_tol)              \
  X(speed_tol)             \
  X(pole_tol)              \
  X(initial_step)          \
  X(min_step)              \
  X(max_step)              \
  X(max_turning_angle)     \
  X(event_slowdown_margin) \
  X(max_newton_iters)      \
  X(max_steps_per_branch)  \
  X(max_curves)            \
  X(dedup_tol)             \
  X(closure_tol)           \
  X(bisection_iters)
// One field list per option family, shared by Defaults and the input conversion.
#define ASSIGN_FIELD(name) to.name = from.name;
a::Family1DParams Options(const LUMICE_AnalyzeFamilyOptions& from) {
  a::Family1DParams to;
  FAMILY_FIELDS(ASSIGN_FIELD)
  if (!a::ValidateParams(to)) {
    throw std::invalid_argument("family options");
  }
  return to;
}
a::CausticContinuationParams Options(const LUMICE_AnalyzeCausticOptions& from) {
  a::CausticContinuationParams to;
  CAUSTIC_FIELDS(ASSIGN_FIELD)
  if (!a::ValidateParams(to)) {
    throw std::invalid_argument("caustic options");
  }
  return to;
}
lumice::Distribution Distribution(const LUMICE_AnalyzeDistribution& x) {
  lumice::DistributionType type;
  switch (x.type) {
    case 0:
      type = lumice::DistributionType::kNoRandom;
      break;
    case 1:
      type = lumice::DistributionType::kUniform;
      break;
    case 2:
      type = lumice::DistributionType::kGaussian;
      break;
    case 3:
      type = lumice::DistributionType::kZigzag;
      break;
    case 4:
      type = lumice::DistributionType::kLaplacian;
      break;
    case 5:
      type = lumice::DistributionType::kGaussianLegacy;
      break;
    default:
      throw std::invalid_argument("distribution type");
  }
  return { type, x.center, x.spread };
}
lumice::AxisDistribution AxisLaw(const LUMICE_AnalyzeAxisLaw& law) {
  lumice::AxisDistribution d;
  d.azimuth_dist = Distribution(law.azimuth);
  d.latitude_dist = Distribution(law.latitude);
  d.roll_dist = Distribution(law.roll);
  return d;
}
std::unique_ptr<a::AxisPoseDensity> RefinementDensity(const LUMICE_AnalyzeAxisLaw* law) {
  return law ? std::make_unique<a::AxisPoseDensity>(AxisLaw(*law)) : nullptr;
}
}  // namespace

void LUMICE_AnalyzePathDestroy(LUMICE_AnalyzePath** path) {
  Destroy(path);
}
void LUMICE_AnalyzeDensityDestroy(LUMICE_AnalyzeDensity** density) {
  Destroy(density);
}
void LUMICE_AnalyzeResultDestroy(LUMICE_AnalyzeResult** result) {
  Destroy(result);
}

LUMICE_ErrorCode LUMICE_AnalyzeControlCreate(LUMICE_AnalyzeControl** out) {
  if (!out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] { *out = std::make_unique<LUMICE_AnalyzeControl>().release(); });
}
void LUMICE_AnalyzeControlCancel(LUMICE_AnalyzeControl* control) {
  if (control) {
    control->token.RequestCancel();
  }
}
void LUMICE_AnalyzeControlDestroy(LUMICE_AnalyzeControl** control) {
  Destroy(control);
}

LUMICE_ErrorCode LUMICE_AnalyzePathCreate(const LUMICE_AnalyzeCrystal* crystal, const int* faces, int face_count,
                                          double refractive_index, LUMICE_AnalyzePath** out) {
  if (!crystal || !faces || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out || face_count < 1 || face_count > a::kMaxFaceCount) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    auto value = std::make_unique<LUMICE_AnalyzePath>(Shape(*crystal), std::vector<int>(faces, faces + face_count),
                                                      refractive_index);
    *out = value.release();
  });
}
LUMICE_ErrorCode LUMICE_AnalyzePathDecompose(const LUMICE_AnalyzePath* path, LUMICE_AnalyzeDecomposition* out) {
  Clear(out);
  if (!path || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  const auto& x = path->value.decomposition();
  Copy(x.fold_matrix, out->fold_matrix);
  Copy(x.entry_normal, out->entry_normal);
  Copy(x.unfolded_exit_normal, out->unfolded_exit_normal);
  out->fold_dot = x.fold_dot;
  out->wedge_angle = x.wedge_angle;
  out->cosine_tolerance = x.cosine_tolerance;
  out->slab = x.slab;
  out->identity = x.identity;
  out->has_fixed_axis = x.fixed_axis.has_value();
  if (x.fixed_axis) {
    Copy(*x.fixed_axis, out->fixed_axis);
  }
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzePathEvaluateU(const LUMICE_AnalyzePath* path, const double u[3],
                                             LUMICE_AnalyzeFieldSample* sample, LUMICE_AnalyzeFieldJet* jet) {
  Clear(sample);
  Clear(jet);
  if (!path || !u || !sample) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (!a::ValidateUnitVector(u)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    const auto x = path->value.EvaluateU(u);
    sample->d_p = x.d_p;
    sample->d_value = x.d_value;
    sample->d_p_grazing = x.d_p_grazing;
    sample->d_p_exit_limit = x.d_p_exit_limit;
    sample->a_p = x.a_p;
    sample->t_p = x.t_p;
    sample->v_p = x.v_p;
    sample->location = static_cast<int>(x.location);
    Copy(x.margins, sample->margins);
    sample->margin_count = x.margin_count;
    Copy(x.validity_margins, sample->validity_margins);
    sample->validity_count = x.validity_count;
    if (jet) {
      const auto j = path->value.DifferentiateU(u);
      jet->value = j.value;
      Copy(j.tangent_gradient, jet->tangent_gradient);
      for (int i = 0; i < 2; ++i) {
        Copy(j.tangent_basis[i], jet->tangent_basis[i]);
        Copy(j.hessian[i], jet->hessian[i]);
      }
      jet->d_p_dn = j.d_p_dn;
      Copy(j.margins, jet->margins);
      Copy(j.margins_dn, jet->margins_dn);
      jet->margin_count = j.margin_count;
    }
  });
}
LUMICE_ErrorCode LUMICE_AnalyzePathRecover(const LUMICE_AnalyzePath* path, const double u[3], LUMICE_AnalyzeRay* out) {
  Clear(out);
  if (!path || !u || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (!a::ValidateUnitVector(u)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    a::CorridorDiagnostics diagnostics;
    out->area = Wire(path->value.EvaluateAreaU(u, &diagnostics));
    a::RepresentativePath ray;
    out->status = static_cast<int>(path->value.RecoverRepresentativePath(diagnostics, &ray));
    out->contact_count = ray.contact_count;
    for (int i = 0; i < ray.contact_count; ++i) {
      Copy(ray.contacts[i], out->contacts[i]);
    }
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeCriticalDefaults(LUMICE_AnalyzeCriticalOptions* out) {
  Clear(out);
  if (!out) {
    return LUMICE_ERR_NULL_ARG;
  }
  const a::DpCriticalOptions defaults;
  *out = { defaults.seed_count,
           defaults.maximum_iterations,
           defaults.maximum_evaluations,
           defaults.gradient_relative_tolerance,
           defaults.hessian_relative_tolerance,
           defaults.maximum_step,
           defaults.dedup_distance,
           nullptr,
           nullptr };
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzePathCriticalPoints(const LUMICE_AnalyzePath* path,
                                                  const LUMICE_AnalyzeCriticalOptions* options,
                                                  LUMICE_AnalyzeResult** out) {
  if (!path || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    a::DpCriticalOptions native;
    if (options) {
      native = { options->seed_count,
                 options->maximum_iterations,
                 options->maximum_evaluations,
                 options->gradient_relative_tolerance,
                 options->hessian_relative_tolerance,
                 options->maximum_step,
                 options->dedup_distance };
    }
    a::StopToken token;
    auto stop = [&] { return options && options->should_stop && options->should_stop(options->stop_context) != 0; };
    auto result = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kCritical);
    result->critical = a::FindDpCriticalPoints(path->value.field(), native, &token, stop);
    Publish(std::move(result), out);
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeGetCriticalPoints(const LUMICE_AnalyzeResult* result,
                                                 LUMICE_AnalyzeCriticalPoints* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kCritical) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = result->critical_view;
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzePathBoundary(const LUMICE_AnalyzePath* path, LUMICE_AnalyzeResult** out) {
  if (!path || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    auto result = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kBoundary);
    result->boundary = path->value.Boundary();
    Publish(std::move(result), out);
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeGetBoundary(const LUMICE_AnalyzeResult* result, LUMICE_AnalyzeBoundary* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kBoundary) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = result->boundary_view;
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzePathKinks(const LUMICE_AnalyzePath* path, LUMICE_AnalyzeResult** out) {
  if (!path || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    auto result = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kKinks);
    result->kinks = path->value.Kinks();
    Publish(std::move(result), out);
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeGetKinks(const LUMICE_AnalyzeResult* result, const LUMICE_AnalyzeKink** out,
                                        int* count) {
  Clear(out);
  Clear(count);
  if (!result || !out || !count) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kKinks) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = Data(result->kink_views);
  *count = static_cast<int>(result->kink_views.size());
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeManifoldFamily(int family, double roll_rad, LUMICE_AnalyzeManifold* out) {
  Clear(out);
  if (!out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (family < 0 || family > 4 || !std::isfinite(roll_rad)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  a::PoseManifold m;
  switch (family) {
    case 1:
      m = a::PoseManifold::Plate();
      break;
    case 2:
      m = a::PoseManifold::Column();
      break;
    case 3:
      m = a::PoseManifold::Parry();
      m.axes[a::PoseManifold::kAxisRoll] = a::PoseAxis::PinnedRad(roll_rad);
      break;
    case 4:
      m = a::PoseManifold::Lowitz();
      m.axes[a::PoseManifold::kAxisRoll] = a::PoseAxis::PinnedRad(roll_rad);
      break;
    default:
      break;
  }
  for (int i = 0; i < 3; ++i) {
    const auto& x = m.axes[i];
    out->axes[i] = { x.free, x.value, x.min_val, x.max_val, x.periodic };
  }
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeManifoldValidate(const LUMICE_AnalyzeManifold* manifold, int* dimension) {
  Clear(dimension);
  if (!manifold || !dimension) {
    return LUMICE_ERR_NULL_ARG;
  }
  return Guard([&] { *dimension = Manifold(*manifold).Dimension(); });
}
LUMICE_ErrorCode LUMICE_AnalyzeTraceDefaults(LUMICE_AnalyzeFamilyOptions* family,
                                             LUMICE_AnalyzeCausticOptions* caustic) {
  if (!family && !caustic) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (family) {
    auto& to = *family;
    const a::Family1DParams from;
    FAMILY_FIELDS(ASSIGN_FIELD)
    to.density_law = nullptr;
  }
  if (caustic) {
    auto& to = *caustic;
    const a::CausticContinuationParams from;
    CAUSTIC_FIELDS(ASSIGN_FIELD)
    to.density_law = nullptr;
  }
  return LUMICE_OK;
}
#undef ASSIGN_FIELD
#undef FAMILY_FIELDS
#undef CAUSTIC_FIELDS

LUMICE_ErrorCode LUMICE_AnalyzeTraceFamily1D(const LUMICE_AnalyzePath* path, const double sun[3],
                                             const LUMICE_AnalyzeManifold* manifold,
                                             const LUMICE_AnalyzeFamilyOptions* options, LUMICE_AnalyzeResult** out) {
  return LUMICE_AnalyzeTraceFamily1DControlled(path, sun, manifold, options, nullptr, out);
}
LUMICE_ErrorCode LUMICE_AnalyzeTraceFamily1DControlled(const LUMICE_AnalyzePath* path, const double sun[3],
                                                       const LUMICE_AnalyzeManifold* manifold,
                                                       const LUMICE_AnalyzeFamilyOptions* options,
                                                       const LUMICE_AnalyzeControl* control,
                                                       LUMICE_AnalyzeResult** out) {
  if (!path || !sun || !manifold || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out || !a::ValidateUnitVector(sun)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    const auto m = Manifold(*manifold);
    if (m.Dimension() != 1) {
      throw std::invalid_argument("expected 1D manifold");
    }
    const auto p = options ? Options(*options) : a::Family1DParams{};
    const auto density = RefinementDensity(options ? options->density_law : nullptr);
    const auto& f = path->value.field();
    a::Corridor corridor(path->normals, path->polygons, path->slots.data(), f.SlotCount());
    auto r = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kTrace);
    a::DiscoveryStop stop;
    stop.token = control ? &control->token : nullptr;
    r->trace = a::TraceFamily1D(f.table(), f.slots(), f.SlotCount(), f.RefractiveIndex(), sun, m, &corridor, p,
                                control ? &stop : nullptr, density.get());
    Publish(std::move(r), out);
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeTraceCausticLocus(const LUMICE_AnalyzePath* path, const double sun[3],
                                                 const LUMICE_AnalyzeManifold* manifold,
                                                 const LUMICE_AnalyzeCausticOptions* options,
                                                 LUMICE_AnalyzeResult** out) {
  return LUMICE_AnalyzeTraceCausticLocusControlled(path, sun, manifold, options, nullptr, out);
}
LUMICE_ErrorCode LUMICE_AnalyzeTraceCausticLocusControlled(const LUMICE_AnalyzePath* path, const double sun[3],
                                                           const LUMICE_AnalyzeManifold* manifold,
                                                           const LUMICE_AnalyzeCausticOptions* options,
                                                           const LUMICE_AnalyzeControl* control,
                                                           LUMICE_AnalyzeResult** out) {
  if (!path || !sun || !manifold || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out || !a::ValidateUnitVector(sun)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    const auto m = Manifold(*manifold);
    if (m.Dimension() != 2) {
      throw std::invalid_argument("expected 2D manifold");
    }
    const auto p = options ? Options(*options) : a::CausticContinuationParams{};
    const auto density = RefinementDensity(options ? options->density_law : nullptr);
    const auto& f = path->value.field();
    a::Corridor corridor(path->normals, path->polygons, path->slots.data(), f.SlotCount());
    auto r = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kTrace);
    a::DiscoveryStop stop;
    stop.token = control ? &control->token : nullptr;
    r->trace = a::TraceCausticLocus(f.table(), f.slots(), f.SlotCount(), f.RefractiveIndex(), sun, m, &corridor, p,
                                    control ? &stop : nullptr, density.get());
    for (auto& curve : r->trace.curves) {
      // Resolve residual-driven arc tails once, before freezing segments for every consumer.
      // Require a resolved point-image witness and negligible sky motion per pose length;
      // a small but genuinely moving arc must not become a point merely because it is short.
      const double resolution = 1e-10 * std::min(1.0, curve.nodes.empty() ? 0.0 : curve.nodes.back().arclength);
      if (curve.kind == a::PoseCurveKind::kCaustic2D && !curve.nodes.empty() &&
          std::any_of(curve.segments.begin(), curve.segments.end(),
                      [](const auto& s) { return s.kind == a::CurveSegmentKind::kPointImage; }) &&
          std::all_of(curve.nodes.begin(), curve.nodes.end(), [&](const auto& node) {
            double delta[3];
            for (int i = 0; i < 3; ++i) {
              delta[i] = node.sky[i] - curve.nodes.front().sky[i];
            }
            return a::so3::Norm3(delta) <= resolution;
          })) {
        for (auto& segment : curve.segments) {
          segment.kind = a::CurveSegmentKind::kPointImage;
        }
      }
    }
    Publish(std::move(r), out);
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeMirrorResult(const LUMICE_AnalyzeResult* source, const LUMICE_AnalyzeManifold* manifold,
                                            const double sun[3], const double mirror_matrix[9], int* out_compatible,
                                            LUMICE_AnalyzeResult** out) {
  Clear(out_compatible);
  if (!source || !manifold || !sun || !mirror_matrix || !out_compatible || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out || source->kind != LUMICE_AnalyzeResult::Kind::kTrace || !a::ValidateUnitVector(sun)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    const auto m = Manifold(*manifold);
    double neg_g[9], gt[9];
    for (int i = 0; i < 9; ++i) {
      neg_g[i] = -mirror_matrix[i];
      gt[i] = mirror_matrix[3 * (i % 3) + i / 3];
    }
    if (!a::ValidateRotation(neg_g)) {
      throw std::invalid_argument("improper orthogonal carrier required");
    }
    // D6h carriers preserve the c-axis line. Their exact affine Euler maps avoid
    // the inverse chart's arbitrary roll=0 gauge at a pole.
    const double z_sign = mirror_matrix[8] > 0 ? 1 : -1;
    if (std::abs(mirror_matrix[8] - z_sign) > 1e-12) {
      return;
    }
    const double phase = std::atan2(mirror_matrix[3], mirror_matrix[0]);
    const double phi = std::atan2(sun[1], sun[0]);
    const double slope[3] = { -1, z_sign, -z_sign };
    const double offset[3] = { 2 * phi + (z_sign < 0 ? lumice::math::kPiD : 0), z_sign < 0 ? lumice::math::kPiD : 0,
                               -phase };
    // A node-only test cannot certify empty support: the entire domain must map onto itself.
    for (int k = 0; k < 3; ++k) {
      const auto& axis = m.axes[k];
      if (axis.free && axis.periodic) {
        continue;
      }
      const double center = axis.free ? 0.5 * (axis.min_val + axis.max_val) : axis.value;
      const double delta = slope[k] * center + offset[k] - center;
      if (std::abs(k == 1 ? delta : std::remainder(delta, 2 * lumice::math::kPiD)) > 1e-12 ||
          (axis.free && k != 1 && axis.Span() > 2 * lumice::math::kPiD)) {
        return;
      }
    }
    const double perp[3] = { -std::sin(phi), std::cos(phi), 0 };
    double sky_mirror[9];
    for (int i = 0; i < 9; ++i) {
      sky_mirror[i] = (i / 3 == i % 3 ? 1.0 : 0.0) - 2 * perp[i / 3] * perp[i % 3];
    }
    auto vector = [](const double matrix[9], double v[3]) {
      double copy[3];
      a::so3::Copy3(v, copy);
      for (int i = 0; i < 3; ++i) {
        v[i] = matrix[3 * i] * copy[0] + matrix[3 * i + 1] * copy[1] + matrix[3 * i + 2] * copy[2];
      }
    };
    auto transform = [&](double param[3], double pose[9], double* sky) {
      double tmp[9], mapped[9], rebuilt[9];
      a::so3::MatMul(sky_mirror, pose, tmp);
      a::so3::MatMul(tmp, gt, mapped);
      for (int k = 0; k < 3; ++k) {
        param[k] = slope[k] * param[k] + offset[k];
        const auto& axis = m.axes[k];
        if (axis.periodic || k != a::PoseManifold::kAxisZenith) {
          const double lo = axis.free ? axis.min_val : axis.value - lumice::math::kPiD;
          const double period = 2 * lumice::math::kPiD;
          param[k] -= period * std::floor((param[k] - lo) / period);
        }
        if (!axis.free) {
          if (std::abs(param[k] - axis.value) > 1e-12) {
            return false;
          }
          param[k] = axis.value;
        } else if (!axis.periodic && !(param[k] > axis.min_val && param[k] < axis.max_val)) {
          return false;
        }
      }
      a::EulerPose(param[0], param[1], param[2], rebuilt);
      for (int k = 0; k < 9; ++k) {
        if (!std::isfinite(rebuilt[k]) || std::abs(rebuilt[k] - mapped[k]) >= 1e-12) {
          return false;
        }
      }
      std::copy_n(mapped, 9, pose);
      if (sky) {
        vector(sky_mirror, sky);
      }
      return true;
    };
    auto result = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kTrace);
    result->trace = source->trace;
    for (auto& curve : result->trace.curves) {
      for (auto& node : curve.nodes) {
        if (!transform(node.param, node.pose, node.sky)) {
          return;
        }
        vector(mirror_matrix, node.u);
        node.tangent[0] *= -1;
        node.tangent[1] *= z_sign;
        node.tangent[2] *= -z_sign;
        // The chart is a private, oriented quotient coordinate, not an Euler angle.
        // Reconstruct it from the mirrored witness on demand; keep all scalar integrals.
        node.fiber.has_chart = false;
      }
      for (auto& event : curve.events) {
        if (!transform(event.param, event.pose, event.sky)) {
          return;
        }
      }
    }
    Publish(std::move(result), out);
    *out_compatible = 1;
  });
}

LUMICE_ErrorCode LUMICE_AnalyzeGetTraceInfo(const LUMICE_AnalyzeResult* result, LUMICE_AnalyzeTraceInfo* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (!HasCurves(result)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = { static_cast<int>(result->curves.size()), result->trace.generic_rank, result->trace.stop_requested,
           Wire(result->trace.coverage) };
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeGetCurve(const LUMICE_AnalyzeResult* result, int curve_index, LUMICE_AnalyzeCurve* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (!HasCurve(result, curve_index)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = result->curves[static_cast<size_t>(curve_index)].view;
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeDensityCreate(const LUMICE_AnalyzeAxisLaw* law, LUMICE_AnalyzeDensity** out) {
  if (!law || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    lumice::AxisDistribution d = AxisLaw(*law);
    auto value = std::make_unique<LUMICE_AnalyzeDensity>(d);
    *out = value.release();
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeDensityEvaluate(const LUMICE_AnalyzeDensity* density, const double pose[9],
                                               LUMICE_AnalyzeDensityValue* rho, LUMICE_AnalyzeDensityValue* log_rho) {
  Clear(rho);
  Clear(log_rho);
  if (!density || !pose || !rho || !log_rho) {
    return LUMICE_ERR_NULL_ARG;
  }
  return Guard([&] {
    std::array<double, 9> rotation;
    std::copy_n(pose, 9, rotation.begin());
    *rho = Wire(density->value.Evaluate(rotation));
    *log_rho = Wire(density->value.LogDensity(rotation));
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeDensityVariances(const LUMICE_AnalyzeDensity* density, LUMICE_AnalyzeVariances* out) {
  Clear(out);
  if (!density || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  const auto x = density->value.Variances();
  *out = { x.sigma2_az, x.sigma2_lat, x.sigma2_roll, density->value.MomentFlags() };
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeBandSum(const LUMICE_AnalyzePath* path, const LUMICE_AnalyzeDensity* density,
                                       const double sun[3], int sample_count, const LUMICE_AnalyzeSkyPixel* pixels,
                                       int pixel_count, const LUMICE_AnalyzeControl* control,
                                       LUMICE_AnalyzeResult** out) {
  return LUMICE_AnalyzeBandSumWithOptions(path, density, sun, sample_count, pixels, pixel_count, nullptr, control, out);
}
LUMICE_ErrorCode LUMICE_AnalyzeBandDefaults(LUMICE_AnalyzeBandOptions* out) {
  if (!out) {
    return LUMICE_ERR_NULL_ARG;
  }
  *out = {};
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeBandSumWithOptions(const LUMICE_AnalyzePath* path, const LUMICE_AnalyzeDensity* density,
                                                  const double sun[3], int sample_count,
                                                  const LUMICE_AnalyzeSkyPixel* pixels, int pixel_count,
                                                  const LUMICE_AnalyzeBandOptions* options,
                                                  const LUMICE_AnalyzeControl* control, LUMICE_AnalyzeResult** out) {
  if (options && (!std::isfinite(options->min_half_width_rad) || options->min_half_width_rad < 0 ||
                  options->min_half_width_rad >= 3.14159265358979323846 ||
                  (options->smooth_kernel != 0 && options->smooth_kernel != 1))) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  if (!path || !density || !sun || !out || (pixel_count > 0 && !pixels)) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out || pixel_count < 1 || sample_count < 1 || sample_count > LUMICE_ANALYZE_MAX_BAND_SAMPLES ||
      !a::ValidateUnitVector(sun)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    auto result = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kBandSum);
    auto& view = result->band_view;
    a::DiscoveryStop stop;
    stop.token = control ? &control->token : nullptr;
    // Same direction conversion at both ends: Analyze uses sight lines, BandSum uses propagation.
    auto propagation = [](const double sky[3], double dst[3]) {
      if (!a::ValidateUnitVector(sky)) {
        throw std::invalid_argument("sky direction");
      }
      const double norm = std::hypot(sky[0], sky[1], sky[2]);
      for (int k = 0; k < 3; ++k) {
        dst[k] = -sky[k] / norm;
      }
    };
    double incident[3];
    propagation(sun, incident);
    std::vector<double> centres, corners, omega;
    for (int p = 0; p < pixel_count; ++p) {
      if ((p % 256) == 0 && control && stop.Stopped()) {
        break;  // The same latched token reaches the kernel; it owns all stop/refusal metadata.
      }
      if (!std::isfinite(pixels[p].solid_angle) || pixels[p].solid_angle <= 0) {
        throw std::invalid_argument("pixel solid angle");
      }
      double v[3];
      propagation(pixels[p].centre, v);
      centres.insert(centres.end(), v, v + 3);
      for (const auto& c : pixels[p].corners) {
        propagation(c, v);
        corners.insert(corners.end(), v, v + 3);
      }
      omega.push_back(pixels[p].solid_angle);
    }
    const auto& f = path->value.field();
    const a::PixelTable grid{ Count(omega.size()), centres.data(), corners.data(), omega.data() };
    const auto band =
        options ? a::BandSum(path->normals, path->polygons, path->slots.data(), f.SlotCount(), f.RefractiveIndex(),
                             incident, sample_count, grid, density->value,
                             a::BandSumOptions{ options->min_half_width_rad, options->smooth_kernel != 0, 0 },
                             control ? &stop : nullptr) :
                  a::BandSum(path->normals, path->polygons, path->slots.data(), f.SlotCount(), f.RefractiveIndex(),
                             incident, sample_count, grid, density->value, control ? &stop : nullptr);
    view.completed_samples = band.completed_samples;
    view.pinned = band.pinned;
    view.truncated = band.truncated;
    view.rank_zero = band.rank_zero;
    view.point_mass_pixel = band.point_mass_pixel;
    view.mass = band.m;
    view.mass_error = band.m_error;
    view.mass_converged = band.m_converged;
    view.density_flags = band.density_flags;
    result->brightness.reserve(band.pixels.size());
    for (const auto& pixel : band.pixels) {
      result->brightness.push_back(pixel.value);
    }
    Publish(std::move(result), out);
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeGetBandMap(const LUMICE_AnalyzeResult* result, LUMICE_AnalyzeBandMap* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kBandSum) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = result->band_view;
  return LUMICE_OK;
}

LUMICE_ErrorCode LUMICE_AnalyzeBoundaryDefaults(LUMICE_AnalyzeBoundaryOptions* out) {
  if (!out) {
    return LUMICE_ERR_NULL_ARG;
  }
  const a::BoundaryOptions p;
  *out = { p.grid_n, p.max_evaluations, p.max_step, p.q_tolerance, p.max_refinement };
  return LUMICE_OK;
}
namespace {
LUMICE_ErrorCode TraceBoundaries(const LUMICE_AnalyzePath* path, const double sun[3],
                                 const LUMICE_AnalyzeManifold* manifold, const LUMICE_AnalyzeBoundaryOptions* options,
                                 const LUMICE_AnalyzeControl* control, LUMICE_AnalyzeResult** out,
                                 decltype(&a::TraceCorridorBoundaries) trace) {
  if (!path || !sun || !manifold || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out || !a::ValidateUnitVector(sun)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    const auto m = Manifold(*manifold);
    if (m.Dimension() != 2) {
      throw std::invalid_argument("expected Q2 manifold");
    }
    a::BoundaryOptions p;
    if (options) {
      p = { options->grid_n,      options->max_evaluations, options->max_step,
            options->q_tolerance, options->max_refinement,  nullptr };
    }
    a::DiscoveryStop stop;
    stop.token = control ? &control->token : nullptr;
    p.stop = control ? &stop : nullptr;
    auto r = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kBoundaryTrace);
    r->boundary_trace = trace(path->normals, path->polygons, path->slots.data(), Count(path->slots.size()),
                              path->value.field().RefractiveIndex(), sun, m, p);
    if (r->boundary_trace.status == a::BoundaryStatus::kInvalidInput) {
      throw std::invalid_argument("boundary options/context");
    }
    r->boundary_info.options = { p.grid_n, p.max_evaluations, p.max_step, p.q_tolerance, p.max_refinement };
    r->boundary_path =
        std::make_unique<LUMICE_AnalyzePath>(path->shape, path->value.faces(), path->value.field().RefractiveIndex());
    r->boundary_manifold = m;
    std::copy_n(sun, 3, r->boundary_sun.begin());
    Publish(std::move(r), out);
  });
}
}  // namespace

LUMICE_ErrorCode LUMICE_AnalyzeTraceCorridorBoundariesControlled(const LUMICE_AnalyzePath* path, const double sun[3],
                                                                 const LUMICE_AnalyzeManifold* manifold,
                                                                 const LUMICE_AnalyzeBoundaryOptions* options,
                                                                 const LUMICE_AnalyzeControl* control,
                                                                 LUMICE_AnalyzeResult** out) {
  return TraceBoundaries(path, sun, manifold, options, control, out, a::TraceCorridorBoundaries);
}
LUMICE_ErrorCode LUMICE_AnalyzeTraceGrazingBoundariesControlled(const LUMICE_AnalyzePath* path, const double sun[3],
                                                                const LUMICE_AnalyzeManifold* manifold,
                                                                const LUMICE_AnalyzeBoundaryOptions* options,
                                                                const LUMICE_AnalyzeControl* control,
                                                                LUMICE_AnalyzeResult** out) {
  return TraceBoundaries(path, sun, manifold, options, control, out, a::TraceGrazingBoundaries);
}
LUMICE_ErrorCode LUMICE_AnalyzeGetBoundaryTrace(const LUMICE_AnalyzeResult* result, LUMICE_AnalyzeBoundaryTrace* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kBoundaryTrace) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = result->boundary_info;
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeGetBoundaryArc(const LUMICE_AnalyzeResult* result, int piece_index,
                                              LUMICE_AnalyzeBoundaryArc* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kBoundaryTrace || piece_index < 0 ||
      static_cast<size_t>(piece_index) >= result->boundary_arcs.size()) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = result->boundary_arcs[static_cast<size_t>(piece_index)].view;
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeLampDefaults(LUMICE_AnalyzeLampOptions* out) {
  if (!out) {
    return LUMICE_ERR_NULL_ARG;
  }
  const a::LampOutlineOptions p;
  *out = { p.grid_n, p.max_evaluations, p.max_step, p.max_sky_step };
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeTraceLampOutlineControlled(const LUMICE_AnalyzePath* path, const double lamp[3],
                                                          const LUMICE_AnalyzeManifold* manifold,
                                                          const LUMICE_AnalyzeLampOptions* options,
                                                          const LUMICE_AnalyzeControl* control,
                                                          LUMICE_AnalyzeResult** out) {
  if (!path || !lamp || !manifold || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out || !a::ValidateUnitVector(lamp)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    a::LampLaw law;
    if (!a::LampLawOf(Manifold(*manifold), &law)) {
      throw std::invalid_argument("expected a free azimuth and at most one more full circle");
    }
    a::LampOutlineOptions p;
    if (options) {
      p.grid_n = options->grid_n;
      p.max_evaluations = options->max_evaluations;
      p.max_step = options->max_step;
      p.max_sky_step = options->max_sky_step;
    }
    a::DiscoveryStop stop;
    stop.token = control ? &control->token : nullptr;
    p.stop = control ? &stop : nullptr;
    const auto outline =
        a::TraceLampOutline(path->normals, path->polygons, path->slots.data(), Count(path->slots.size()),
                            path->value.field().RefractiveIndex(), law, lamp, p);
    if (outline.status == a::BoundaryStatus::kInvalidInput) {
      throw std::invalid_argument("lamp outline options/context");
    }
    auto r = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kLampOutline);
    for (const auto& line : outline.lines) {
      r->lamp_lines.emplace_back(line);
    }
    r->lamp_info = { static_cast<int>(outline.status),
                     Count(outline.lines.size()),
                     outline.collapsed,
                     outline.evaluations,
                     outline.unresolved,
                     outline.placement_continua,
                     outline.globally_complete,
                     a::kLampMaxDistanceRatio,
                     { p.grid_n, p.max_evaluations, p.max_step, p.max_sky_step } };
    Publish(std::move(r), out);
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeGetLampOutline(const LUMICE_AnalyzeResult* result, LUMICE_AnalyzeLampOutline* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kLampOutline) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = result->lamp_info;
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeGetLampLine(const LUMICE_AnalyzeResult* result, int line_index,
                                           LUMICE_AnalyzeLampLine* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kLampOutline || line_index < 0 ||
      static_cast<size_t>(line_index) >= result->lamp_lines.size()) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = result->lamp_lines[static_cast<size_t>(line_index)].view;
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeTirProfileControlled(const LUMICE_AnalyzePath* path,
                                                    const LUMICE_AnalyzeResult* boundaries, int piece_index,
                                                    const LUMICE_AnalyzeDensity* density,
                                                    const LUMICE_AnalyzeProfileOptions* options,
                                                    const LUMICE_AnalyzeControl* control, LUMICE_AnalyzeResult** out) {
  if (!path || !boundaries || !density || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out || boundaries->kind != LUMICE_AnalyzeResult::Kind::kBoundaryTrace || piece_index < 0 ||
      static_cast<size_t>(piece_index) >= boundaries->boundary_trace.arcs.size() ||
      !SameShape(*path, *boundaries->boundary_path) ||
      path->value.field().RefractiveIndex() != boundaries->boundary_path->value.field().RefractiveIndex()) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    const auto& arc = boundaries->boundary_trace.arcs[static_cast<size_t>(piece_index)];
    const a::CurveProfileOptions p =
        options ? a::CurveProfileOptions{ options->context_tolerance, options->grazing_discriminant,
                                          options->rank_relative_tolerance } :
                  a::CurveProfileOptions{};
    a::DiscoveryStop stop;
    stop.token = control ? &control->token : nullptr;
    auto r = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kTirProfile);
    r->tir_profile = a::EvaluateTirProfile(arc, path->value, density->value, boundaries->boundary_manifold,
                                           boundaries->boundary_sun.data(), p, control ? &stop : nullptr);
    r->boundary_trace.arcs.push_back(arc);
    r->boundary_info = boundaries->boundary_info;
    r->tir_piece_index = piece_index;
    Publish(std::move(r), out);
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeGetTirProfile(const LUMICE_AnalyzeResult* result, LUMICE_AnalyzeTirProfile* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kTirProfile) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = { result->boundary_arcs.front().view, result->boundary_info, Data(result->tir_nodes),
           Count(result->tir_nodes.size()), result->tir_profile.stop_requested };
  return LUMICE_OK;
}

LUMICE_ErrorCode LUMICE_AnalyzeProfileDefaults(LUMICE_AnalyzeProfileOptions* out) {
  if (!out) {
    return LUMICE_ERR_NULL_ARG;
  }
  const a::CurveProfileOptions p;
  *out = { p.context_tolerance, p.grazing_discriminant, p.rank_relative_tolerance };
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeProfile(const LUMICE_AnalyzePath* path, const LUMICE_AnalyzeResult* curves,
                                       int curve_index, const LUMICE_AnalyzeDensity* density,
                                       const LUMICE_AnalyzeManifold* manifold, const double sun[3],
                                       const LUMICE_AnalyzePath* const* wavelengths, int wavelength_count,
                                       const LUMICE_AnalyzeProfileOptions* options, LUMICE_AnalyzeResult** out) {
  if (!path || !curves || !density || !manifold || !sun || !out || (wavelength_count > 0 && !wavelengths)) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out || wavelength_count < 0 || !HasCurve(curves, curve_index) || !a::ValidateUnitVector(sun)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    const auto wl = Wavelengths(*path, wavelengths, wavelength_count);
    const a::CurveProfileOptions p =
        options ? a::CurveProfileOptions{ options->context_tolerance, options->grazing_discriminant,
                                          options->rank_relative_tolerance } :
                  a::CurveProfileOptions{};
    auto result = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kProfile);
    result->profile = a::EvaluateCurveProfile(curves->trace.curves[static_cast<size_t>(curve_index)], path->value,
                                              density->value, Manifold(*manifold), sun, wl, p);
    Publish(std::move(result), out);
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeGetProfile(const LUMICE_AnalyzeResult* result, const LUMICE_AnalyzeProfileNode** nodes,
                                          int* count, LUMICE_AnalyzeCoverage* coverage) {
  Clear(nodes);
  Clear(count);
  Clear(coverage);
  if (!result || !nodes || !count || !coverage) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kProfile) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *nodes = Data(result->profile_views);
  *count = static_cast<int>(result->profile_views.size());
  *coverage = Wire(result->profile.coverage);
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeRandomRadialDefaults(LUMICE_AnalyzeRandomRadialOptions* out) {
  if (!out) {
    return LUMICE_ERR_NULL_ARG;
  }
  const a::RandomRadialOptions options;
  *out = { options.lattice_n, options.adaptive_lattice_n, options.adaptive_min_kept, options.bin_count,
           options.include_chromatic_edges };
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeRandomRadialControlled(const LUMICE_AnalyzePath* path,
                                                      const LUMICE_AnalyzePath* const* wavelengths,
                                                      int wavelength_count,
                                                      const LUMICE_AnalyzeRandomRadialOptions* options,
                                                      const LUMICE_AnalyzeControl* control,
                                                      LUMICE_AnalyzeResult** out) {
  if (!path || !out || (wavelength_count > 0 && !wavelengths)) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out || wavelength_count < 0 ||
      (options && options->include_chromatic_edges != 0 && options->include_chromatic_edges != 1)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    const auto wl = Wavelengths(*path, wavelengths, wavelength_count);
    a::RandomRadialOptions native;
    if (options) {
      native = { options->lattice_n, options->adaptive_lattice_n, options->adaptive_min_kept, options->bin_count,
                 options->include_chromatic_edges != 0 };
    }
    a::DiscoveryStop stop;
    stop.token = control ? &control->token : nullptr;
    auto r = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kRandomRadial);
    r->radial = a::RandomRadial(path->value, wl, native, control ? &stop : nullptr);
    Publish(std::move(r), out);
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeGetRandomRadial(const LUMICE_AnalyzeResult* result, LUMICE_AnalyzeRandomRadial* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kRandomRadial) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = result->radial_view;
  return LUMICE_OK;
}

LUMICE_ErrorCode LUMICE_AnalyzeScanCurveTirControlled(const LUMICE_AnalyzePath* path,
                                                      const LUMICE_AnalyzeResult* curves, int curve_index,
                                                      const LUMICE_AnalyzeManifold* manifold, const double sun[3],
                                                      const LUMICE_AnalyzePath* const* wavelengths,
                                                      int wavelength_count, const LUMICE_AnalyzeControl* control,
                                                      LUMICE_AnalyzeResult** out) {
  if (!path || !curves || !manifold || !sun || !out || (wavelength_count > 0 && !wavelengths)) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out || wavelength_count < 0 || !HasCurve(curves, curve_index) || !a::ValidateUnitVector(sun)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    const auto wl = Wavelengths(*path, wavelengths, wavelength_count);
    a::DiscoveryStop stop;
    stop.token = control ? &control->token : nullptr;
    auto r = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kSpectralTir);
    r->spectral_tir = a::ScanCurveTir(curves->trace.curves[static_cast<size_t>(curve_index)], path->value,
                                      Manifold(*manifold), sun, wl, control ? &stop : nullptr);
    Publish(std::move(r), out);
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeGetSpectralTir(const LUMICE_AnalyzeResult* result, LUMICE_AnalyzeSpectralTir* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kSpectralTir) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = { Data(result->spectral_events), Count(result->spectral_events.size()), result->spectral_tir.stop_requested };
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeGetCurveCollapsedSummary(const LUMICE_AnalyzeResult* curves, int curve_index,
                                                        int node_index, LUMICE_AnalyzeCollapsedSummary* out) {
  Clear(out);
  if (!curves || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (!HasCurve(curves, curve_index)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  const auto& curve = curves->trace.curves[static_cast<size_t>(curve_index)];
  if (curve.kind != a::PoseCurveKind::kCollapsed2D || node_index < 0 ||
      static_cast<size_t>(node_index) >= curve.nodes.size()) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = Wire(curve.nodes[static_cast<size_t>(node_index)].fiber);
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeEvaluateCollapsedFiberControlled(
    const LUMICE_AnalyzePath* path, const LUMICE_AnalyzeResult* curves, int curve_index, int node_index,
    const LUMICE_AnalyzeDensity* density, const LUMICE_AnalyzeManifold* manifold, const double sun[3],
    const LUMICE_AnalyzePath* const* wavelengths, int wavelength_count, const LUMICE_AnalyzeControl* control,
    LUMICE_AnalyzeResult** out) {
  if (!path || !curves || !density || !manifold || !sun || !out || (wavelength_count > 0 && !wavelengths)) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out || wavelength_count < 0 || !HasCurve(curves, curve_index) || !a::ValidateUnitVector(sun)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  const auto& curve = curves->trace.curves[static_cast<size_t>(curve_index)];
  if (curve.kind != a::PoseCurveKind::kCollapsed2D || node_index < 0 ||
      static_cast<size_t>(node_index) >= curve.nodes.size()) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    const auto wl = Wavelengths(*path, wavelengths, wavelength_count);
    a::DiscoveryStop stop;
    stop.token = control ? &control->token : nullptr;
    auto r = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kCollapsedFiber);
    r->collapsed_path = std::make_unique<a::PathIntrinsic>(path->value);
    r->collapsed_density = std::make_unique<a::AxisPoseDensity>(density->value);
    r->collapsed_manifold = Manifold(*manifold);
    std::copy_n(sun, 3, r->collapsed_sun.begin());
    std::copy_n(curve.nodes[static_cast<size_t>(node_index)].sky, 3, r->collapsed_fallback_sky.begin());
    for (const auto* wavelength : wl) {
      r->collapsed_wavelengths.push_back(*wavelength);
    }
    r->collapsed =
        a::EvaluateCollapsedFiber(path->value, density->value, r->collapsed_manifold, sun,
                                  curve.nodes[static_cast<size_t>(node_index)], wl, control ? &stop : nullptr, false);
    Publish(std::move(r), out);
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeGetCollapsedFiber(const LUMICE_AnalyzeResult* result,
                                                 LUMICE_AnalyzeCollapsedFiber* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kCollapsedFiber) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = { Wire(result->collapsed.summary),
           Data(result->spectral_summaries),
           Count(result->spectral_summaries.size()),
           Count(result->collapsed.samples.size()),
           result->collapsed.witness_index,
           Data(result->collapsed_intervals),
           Count(result->collapsed.open_intervals.size()) };
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeGetCollapsedFiberSample(const LUMICE_AnalyzeResult* result, int sample_index,
                                                       LUMICE_AnalyzeCollapsedSample* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kCollapsedFiber || sample_index < 0 ||
      static_cast<size_t>(sample_index) >= result->collapsed.samples.size()) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    std::lock_guard<std::mutex> lock(result->collapsed_mutex);
    const auto i = static_cast<size_t>(sample_index);
    const auto& sample = result->collapsed.samples[i];
    auto& snapshot = result->collapsed_profiles[i];
    if (!snapshot) {
      std::vector<const a::PathIntrinsic*> wavelengths;
      for (const auto& wavelength : result->collapsed_wavelengths) {
        wavelengths.push_back(&wavelength);
      }
      auto node = sample.node;
      auto profile = a::EvaluateCollapsedSampleProfile(
          node, sample.main_valid, result->collapsed_fallback_sky.data(), *result->collapsed_path,
          *result->collapsed_density, result->collapsed_manifold, result->collapsed_sun.data(), wavelengths);
      snapshot = std::make_unique<LUMICE_AnalyzeResult::CollapsedSnapshot>(node, profile);
    }
    *out = { Wire(snapshot->first), snapshot->second.view, sample.coordinate, sample.weight, sample.corridor_open };
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeExpandNode(const LUMICE_AnalyzePath* path, const LUMICE_AnalyzeNode* node,
                                          LUMICE_AnalyzeExpansion* out) {
  Clear(out);
  if (!path || !node || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (!a::ValidateUnitVector(node->u)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    const auto x = a::ExpandProfileNode(path->value, Native(*node));
    out->ray.area = Wire(x.area);
    out->ray.status = static_cast<int>(x.status);
    out->ray.contact_count = x.path.contact_count;
    for (int i = 0; i < x.path.contact_count; ++i) {
      Copy(x.path.contacts[i], out->ray.contacts[i]);
    }
    out->direction_count = Count(x.directions.size());
    for (size_t i = 0; i < x.directions.size(); ++i) {
      Copy(x.directions[i], out->directions[i]);
    }
    out->interface_count = Count(x.interface_factors.size());
    std::copy(x.interface_factors.begin(), x.interface_factors.end(), out->interface_factors);
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeChromaticDefaults(LUMICE_AnalyzeChromaticOptions* out) {
  if (!out) {
    return LUMICE_ERR_NULL_ARG;
  }
  const a::ProfileChromaticOptions p;
  *out = { p.parameter_tolerance, p.max_travel, p.maximum_iterations };
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeComputeChromaticShift(const LUMICE_AnalyzePath* red, const LUMICE_AnalyzePath* blue,
                                                     int kind, const LUMICE_AnalyzeManifold* manifold,
                                                     const double sun[3], const LUMICE_AnalyzeNode* seed,
                                                     int internal_index, const LUMICE_AnalyzeChromaticOptions* options,
                                                     LUMICE_AnalyzeChromaticShift* out) {
  Clear(out);
  if (!red || !blue || !manifold || !sun || !seed || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (!CurveKind(kind) || !SameShape(*red, *blue)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    const a::ProfileChromaticOptions p =
        options ? a::ProfileChromaticOptions{ options->parameter_tolerance, options->max_travel,
                                              options->maximum_iterations } :
                  a::ProfileChromaticOptions{};
    const auto shift = a::ProfileChromaticShift(red->value, blue->value, static_cast<a::PoseCurveKind>(kind),
                                                Manifold(*manifold), sun, Native(*seed), internal_index, p);
    out->red = Wire(shift.red);
    out->blue = Wire(shift.blue);
    out->available = shift.available;
    Copy(shift.dx, out->dx);
    out->angle_rad = shift.angle_rad;
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeFiberDefaults(LUMICE_AnalyzeFiberOptions* out) {
  if (!out) {
    return LUMICE_ERR_NULL_ARG;
  }
  const a::ProfileFiberOptions p;
  *out = { p.sample_count,
           p.continuation.maximum_accepted_steps,
           p.continuation.maximum_evaluations,
           p.band_half_width,
           p.cluster_radius,
           p.dedup_distance,
           nullptr };
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeLinkFiber(const LUMICE_AnalyzePath* path, const double sun[3],
                                         const LUMICE_AnalyzeNode* seed, const LUMICE_AnalyzeFiberOptions* options,
                                         LUMICE_AnalyzeResult** out) {
  return LUMICE_AnalyzeLinkFiberControlled(path, sun, seed, options, nullptr, out);
}
LUMICE_ErrorCode LUMICE_AnalyzeLinkFiberControlled(const LUMICE_AnalyzePath* path, const double sun[3],
                                                   const LUMICE_AnalyzeNode* seed,
                                                   const LUMICE_AnalyzeFiberOptions* options,
                                                   const LUMICE_AnalyzeControl* control, LUMICE_AnalyzeResult** out) {
  if (!path || !sun || !seed || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out || !a::ValidateUnitVector(sun)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    a::ProfileFiberOptions p;
    const auto density = RefinementDensity(options ? options->density_law : nullptr);
    if (options) {
      p.sample_count = options->sample_count;
      p.band_half_width = options->band_half_width;
      p.cluster_radius = options->cluster_radius;
      p.dedup_distance = options->dedup_distance;
      p.continuation.maximum_accepted_steps = options->maximum_steps;
      p.continuation.maximum_evaluations = options->maximum_evaluations;
    }
    const auto& f = path->value.field();
    const double incident[3] = { -sun[0], -sun[1], -sun[2] };
    a::IceDiscovery discovery(path->normals, path->polygons, path->slots.data(), f.SlotCount(), f.RefractiveIndex(),
                              incident);
    a::DiscoveryStop stop;
    stop.token = control ? &control->token : nullptr;
    const auto link = a::LinkProfileFiber(discovery, Native(*seed), p, control ? &stop : nullptr);
    const auto& d = link.output;
    auto r = std::make_unique<LUMICE_AnalyzeResult>(LUMICE_AnalyzeResult::Kind::kFiber);
    r->fiber = { static_cast<int>(link.status),
                 link.hot_seed_admitted,
                 link.stop_requested,
                 link.hot_component,
                 Count(d.components.size()),
                 Count(d.incomplete.size()),
                 d.pool_count,
                 d.extra_seed_count,
                 d.raw_cluster_count,
                 d.admissible_count,
                 d.dedup_merged,
                 d.arc_stitched,
                 d.arc_backward_failed,
                 d.arc_backward_closed_anomaly,
                 d.incomplete_unnamed_event,
                 d.incomplete_not_converged,
                 d.optical_valid_count,
                 d.optical_band_count,
                 d.closed_corridor_band_count,
                 d.zero_transmission_band_count,
                 d.target_deviation_rad,
                 d.optical_deviation_min_rad,
                 d.optical_deviation_max_rad,
                 static_cast<int>(d.reach_status) };
    r->trace.stop_requested = link.stop_requested;
    r->trace.coverage.budget_truncated = link.stop_requested;
    auto append = [&](const a::TraceResult& trace, int incomplete, int component, int backward, int cause,
                      const a::TraceResult* reverse = nullptr) {
      auto curve = a::PoseCurveFromFiber(trace, sun, seed->sky);
      if (reverse && reverse->PoseCount() > 0) {
        auto back = a::PoseCurveFromFiber(*reverse, sun, seed->sky);
        std::reverse(back.nodes.begin(), back.nodes.end());
        back.nodes.pop_back();  // keep the shared seed only in the forward half
        for (auto& node : back.nodes) {
          node.arclength = -node.arclength;
          for (double& tangent : node.tangent) {
            tangent = -tangent;
          }
        }
        back.nodes.insert(back.nodes.end(), curve.nodes.begin(), curve.nodes.end());
        curve.nodes = std::move(back.nodes);
        for (auto event : back.events) {
          event.arclength = -event.arclength;
          curve.events.push_back(event);
        }
        std::vector<double> coordinates;
        double arclength = 0;
        for (size_t j = 0; j < curve.nodes.size(); ++j) {
          auto& node = curve.nodes[j];
          coordinates.push_back(node.arclength);
          if (j > 0) {
            arclength += a::so3::Distance(curve.nodes[j - 1].pose, node.pose);
          }
          node.arclength = arclength;
        }
        // The fiber adapter emits events on exact nodes; preserve that double linkage before refinement.
        for (auto& event : curve.events) {
          const auto index =
              std::lower_bound(coordinates.begin(), coordinates.end(), event.arclength) - coordinates.begin();
          event.arclength = curve.nodes[index].arclength;
        }
        curve.segments = { { 0, Count(curve.nodes.size()) - 1, a::CurveSegmentKind::kPointImage, true } };
        curve.coverage.closed = curve.coverage.closed || back.coverage.closed;
        curve.coverage.budget_truncated = curve.coverage.budget_truncated || back.coverage.budget_truncated;
        curve.coverage.unresolved_singularities += back.coverage.unresolved_singularities;
        curve.coverage.failed_seeds += back.coverage.failed_seeds;
      }
      r->trace.curves.push_back(std::move(curve));
      if (!incomplete) {
        a::CurveRefinementParams refinement;
        refinement.tolerance = 0.001;  // the presenter integrates this mesh with a left-endpoint rule
        a::RefineFiberPoseCurve(&r->trace.curves.back(), path->value, sun, seed->sky, p.continuation, refinement,
                                density.get());
      }
      const auto& coverage = r->trace.curves.back().coverage;
      auto& total = r->trace.coverage;
      total.closed = total.closed || coverage.closed;
      total.budget_truncated = total.budget_truncated || coverage.budget_truncated;
      total.unresolved_singularities += coverage.unresolved_singularities;
      total.failed_seeds += coverage.failed_seeds;
      r->branches.push_back(
          { incomplete, component, backward, static_cast<int>(trace.status), static_cast<int>(trace.reason), cause });
    };
    for (size_t i = 0; i < d.components.size(); ++i) {
      append(d.components[i].forward, 0, Count(i), 0, -1, &d.components[i].backward);
    }
    for (size_t i = 0; i < d.incomplete.size(); ++i) {
      append(d.incomplete[i].forward, 1, Count(i), 0, static_cast<int>(d.incomplete[i].cause));
      if (d.incomplete[i].backward.PoseCount() > 0) {
        append(d.incomplete[i].backward, 1, Count(i), 1, static_cast<int>(d.incomplete[i].cause));
      }
    }
    Publish(std::move(r), out);
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeGetFiberInfo(const LUMICE_AnalyzeResult* result, LUMICE_AnalyzeFiberInfo* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kFiber) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = result->fiber;
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeGetFiberBranch(const LUMICE_AnalyzeResult* result, int curve_index,
                                              LUMICE_AnalyzeFiberBranch* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (result->kind != LUMICE_AnalyzeResult::Kind::kFiber || !HasCurve(result, curve_index)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  *out = result->branches[static_cast<size_t>(curve_index)];
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_AnalyzeComputePoseCovariance(const LUMICE_AnalyzeDensity* density, const double pose[9],
                                                     LUMICE_AnalyzePoseCovariance* out) {
  Clear(out);
  if (!density || !pose || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  return Guard([&] {
    const auto value = a::AxisPoseCovariance(density->law, pose);
    out->status = static_cast<int>(value.status);
    out->error = value.error;
    Copy(value.sigma_pose, out->sigma_pose);
    out->pole_marginal = value.pole_marginal;
  });
}
LUMICE_ErrorCode LUMICE_AnalyzeSkyBlur(const LUMICE_AnalyzePath* path, const double sun[3], const double pose[9],
                                       const double sigma_pose[9], const LUMICE_AnalyzeNode* node, int curve_kind,
                                       LUMICE_AnalyzeBlur* out) {
  Clear(out);
  if (!path || !sun || !pose || !sigma_pose || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (node && !CurveKind(curve_kind)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    std::array<double, 9> sigma;
    std::copy_n(sigma_pose, 9, sigma.begin());
    const auto& f = path->value.field();
    const double incident[3] = { -sun[0], -sun[1], -sun[2] };
    const auto blur =
        a::PushforwardSkyBlur(f.table(), f.slots(), f.SlotCount(), f.RefractiveIndex(), incident, pose, sigma);
    out->status = static_cast<int>(blur.status);
    out->error = blur.error;
    Copy(blur.sky, out->sky);
    for (int i = 0; i < 2; ++i) {
      Copy(blur.basis[i], out->basis[i]);
      Copy(blur.j_sky[i], out->j_sky[i]);
      Copy(blur.sigma_sky[i], out->sigma_sky[i]);
    }
    out->sigma_major = blur.sigma_major;
    out->sigma_minor = blur.sigma_minor;
    out->major_azimuth = blur.major_azimuth;
    out->azimuth_available = blur.azimuth_available;
    if (node) {
      const auto projection = a::ProjectSkyBlurOnCurve(blur, Native(*node), static_cast<a::PoseCurveKind>(curve_kind));
      out->projection_available = projection.available;
      out->sigma_perp = projection.sigma_perp;
      out->sigma_parallel = projection.sigma_parallel;
    }
  });
}
