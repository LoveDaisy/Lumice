// The crystal edit-modal's 3D mesh view: where CrystalRenderer::ComputeMvp puts a mesh vertex on
// screen. This is a different preview from src/gui/preview_renderer.hpp's sky-dome projection
// (called from app.cpp / app_panels.cpp) — this one is the modal's own camera, called from
// edit_modals.cpp, and it is not reachable through the sky-dome's projection helpers at all.
//
// It guards:
//   - V_rot = Rx(-kCameraTiltDeg) sign convention (camera elevated above origin looks DOWN at the
//     crystal — world +z visible above screen center)
//   - Y-Z swap equivalence: under the GUI mesh swap, mesh +y represents world +z, so the kColumn
//     chain rotation (which maps c-axis to world +x in core conventions) — when applied to a
//     c-axis-aligned mesh vertex — produces a screen-y near zero (c-axis horizontal)
//
// Cross-module guard: if BuildCrystalMeshData ever changes the swap direction, the kColumn half
// fails immediately because the mesh-frame chain output no longer aligns with the V_rot convention.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "gui/axis_presets.hpp"
#include "gui/crystal_preview.hpp"
#include "gui/crystal_renderer.hpp"
#include "gui/gui_state.hpp"

namespace {

// Identity 4x4 column-major.
void Identity4x4(float m[16]) {
  std::memset(m, 0, 16 * sizeof(float));
  m[0] = 1.0f;
  m[5] = 1.0f;
  m[10] = 1.0f;
  m[15] = 1.0f;
}

// Multiply column-major 4x4 MVP by a homogeneous (x, y, z, 1) point. Returns
// {clip_x, clip_y, clip_z, clip_w}; perspective divide is the caller's job.
std::array<float, 4> Mvp4(const float mvp[16], float x, float y, float z) {
  return {
    mvp[0] * x + mvp[4] * y + mvp[8] * z + mvp[12],
    mvp[1] * x + mvp[5] * y + mvp[9] * z + mvp[13],
    mvp[2] * x + mvp[6] * y + mvp[10] * z + mvp[14],
    mvp[3] * x + mvp[7] * y + mvp[11] * z + mvp[15],
  };
}

}  // namespace

// unit/crystal_renderer_camera_tilt_world_z_above_center — With identity
// model rotation and zoom=1, a vertex at world +z (= mesh +y under the GUI
// Y-Z swap) must project ABOVE the screen center AND its surface normal
// must point toward the camera (not away). The "above center" assertion
// alone is insufficient: with V_rot of either sign the top vertex appears
// above center because both "top tilted toward camera" and "top tilted
// away from camera" raise its screen y. The visible-face check (normal·
// (+z_eye) > 0) is what pins the V_rot sign — required for kPlate to show
// its top face (face 1) under the elevated-camera intent rather than the
// bottom face (face 2).
TEST(CrystalRenderer, crystal_renderer_camera_tilt_world_z_above_center) {
  float model[16];
  Identity4x4(model);
  float mvp[16];
  lumice::gui::CrystalRenderer::ComputeMvp(model, /*zoom=*/1.0f, /*width=*/512, /*height=*/512, mvp);

  // World +z is mesh +y (post Y-Z swap). With camera elevated by
  // +kCameraTiltDeg looking down, this vertex must land above center.
  auto top = Mvp4(mvp, 0.0f, 1.0f, 0.0f);
  EXPECT_TRUE(top[3] > 0.0f);
  float ndc_y_top = top[1] / top[3];
  EXPECT_TRUE(ndc_y_top > 0.0f);

  // Symmetric sanity: world -z (mesh -y) must land below center.
  auto bot = Mvp4(mvp, 0.0f, -1.0f, 0.0f);
  EXPECT_TRUE(bot[3] > 0.0f);
  float ndc_y_bot = bot[1] / bot[3];
  EXPECT_TRUE(ndc_y_bot < 0.0f);

  // **Sign-pinning assertion**: the top face's normal (world +z = mesh +y
  // for identity model) must point TOWARD the camera in eye space, i.e.,
  // its eye-space z component is positive (eye-space +z is out of screen
  // toward the viewer in OpenGL). Below: transform the (0,1,0) direction
  // by V_rot only — translation drops out for direction vectors, and
  // model is identity. Equivalently we read the y column of (V_rot ·
  // model) and check its z entry. This catches a sign flip that the
  // ndc_y > 0 check above cannot.
  // V_rot is the only rotation in the view chain (model = identity), so
  // its 3x3 entries are recoverable by inverting the projection's effect
  // on a direction vector — easier path: re-derive V_rot expectations
  // from a known input. We compute the eye-space position of the top
  // vertex and check that, after subtracting the camera-back translation,
  // its z is positive (toward camera).
  // dist = ComputeDist(zoom=1) ≈ 3.73; eye-space z of (0,1,0) post-V_rot
  // is sin(kCameraTiltDeg) ≈ 0.26 (for positive Rx angle) or -0.26
  // (negative angle). After T(0,0,-dist) the absolute z is ≈ -dist;
  // adding back +dist recovers the rotation contribution.
  auto top_world_eye = Mvp4(mvp, 0.0f, 1.0f, 0.0f);  // already in clip space
  // Reconstruct eye-space z from clip: clip_w = -eye_z (OpenGL).
  float eye_z_top = -top_world_eye[3];  // = -dist + V_rot's z contribution
  // Compare against what dist alone would produce (no rotation): -dist.
  // If V_rot tilts top TOWARD camera, eye_z_top is closer to zero
  // (less negative); if AWAY, it is further from zero (more negative).
  float dist_alone = -lumice::gui::CrystalRenderer::ComputeDist(1.0f);
  EXPECT_TRUE(eye_z_top > dist_alone);  // strictly greater (less negative) → top tilts toward camera
}

// unit/crystal_renderer_kcolumn_caxis_horizontal — With the kColumn default
// (chain + swap-wrapped to mesh frame) as the model matrix and a vertex at
// the c-axis (mesh +y, which represents world +z under the swap), the rotation
// maps mesh +y to mesh +x (horizontal). With V_rot only adding a small camera
// elevation, the resulting screen y stays close to zero — the c-axis appears
// horizontal. This guards the joint correctness of (a) ChainRotationToMatrix,
// (b) the swap wrap inside DefaultPreviewRotation, and (c) the V_rot sign.
TEST(CrystalRenderer, crystal_renderer_kcolumn_caxis_horizontal) {
  // Use DefaultPreviewRotation — the same path used by the runtime, which
  // applies the mesh swap wrap so the rotation is geometrically valid for
  // mesh-space vertices.
  float model[16];
  lumice::gui::DefaultPreviewRotation(lumice::gui::AxisPreset::kColumn, nullptr, model);

  float mvp[16];
  lumice::gui::CrystalRenderer::ComputeMvp(model, /*zoom=*/1.0f, /*width=*/512, /*height=*/512, mvp);

  // Apply MVP to mesh +y (the c-axis). After the wrapped chain the c-axis
  // lies along mesh +x (horizontal); kCameraTiltDeg adds a tiny screen-y
  // offset that stays well within tolerance.
  auto p = Mvp4(mvp, 0.0f, 1.0f, 0.0f);
  EXPECT_TRUE(p[3] > 0.0f);
  float ndc_y = p[1] / p[3];
  EXPECT_TRUE(std::fabs(ndc_y) < 0.1f);
}

// The modal preview's trackball, which is the other half of the same camera: ComputeMvp decides
// where a vertex lands, ApplyTrackballRotation decides which way the crystal is facing when it gets
// there. A drag is a Rodrigues rotation about one mesh axis per component, left-multiplied onto the
// running matrix — dx spins about mesh +y (world +z, a vertical spin), dy tilts about mesh +x
// (world +x, the camera-right axis). The Y-Z swap is why those two axes are not the ones a reader
// would name from the world convention.
//
// This lives here rather than in gui_test because it needs neither a frame nor an input event: the
// function is pure arithmetic over a global matrix, and it used to be asserted from a GUI case that
// opened no window and clicked nothing. Running it in this target means it runs on all three CI
// platforms rather than on the one that has a display.
TEST(CrystalRenderer, trackball_drag_rotates_about_the_axis_the_component_names) {
  auto check_axis = [](const char* label, float dx, float dy, bool about_mesh_x) {
    for (int i = 0; i < 16; ++i) {
      lumice::gui::g_crystal_rotation[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    }
    lumice::gui::ApplyTrackballRotation(dx, dy);

    // The angle law (magnitude x 0.01 rad/px) is mirrored rather than re-derived: what is under
    // test is the AXIS and the composition order, and a mirrored constant that drifted would show
    // up as every element disagreeing rather than as a silent pass.
    const float angle = std::sqrt(dx * dx + dy * dy) * 0.01f;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    float expected[16] = { 0 };
    expected[15] = 1.0f;
    if (about_mesh_x) {
      // Rx: e1 unchanged; e2 -> (0, c, s); e3 -> (0, -s, c).
      expected[0] = 1.0f;
      expected[5] = c;
      expected[6] = s;
      expected[9] = -s;
      expected[10] = c;
    } else {
      // Ry: e1 -> (c, 0, -s); e2 unchanged; e3 -> (s, 0, c).
      expected[0] = c;
      expected[2] = -s;
      expected[5] = 1.0f;
      expected[8] = s;
      expected[10] = c;
    }
    for (int i = 0; i < 16; ++i) {
      EXPECT_NEAR(lumice::gui::g_crystal_rotation[i], expected[i], 1e-5f) << label << " at index " << i;
    }
  };

  check_axis("dx>0 rotates about mesh +y (world +z)", 10.0f, 0.0f, /*about_mesh_x=*/false);
  check_axis("dy>0 rotates about mesh +x (world +x)", 0.0f, 10.0f, /*about_mesh_x=*/true);
}

TEST(CrystalRenderer, EdgeFacingUsesBothNormalsPerspectiveTranslationAndRotation) {
  const float vertices[]{ -1, 0, 0, 1, 0, 0 };
  const int edge[]{ 0, 1 };
  const float front[]{ 0, 0, 1, 0, 0, 1 }, back[]{ 0, 0, -1, 0, 0, -1 };
  const float silhouette[]{ 0, 0, -1, 0, 0, 1 };
  const float tangent[]{ 1, 0, 0, 1, 0, 0 };
  float model[16], camera[16], eye[16];
  Identity4x4(model);
  Identity4x4(camera);
  lumice::gui::CrystalRenderer::ComputeModelView(model, 1, camera, eye);
  const float contact[]{ 0, 0, 0 };
  EXPECT_TRUE(lumice::gui::CrystalRenderer::FaceFrontFacing(contact, front, eye));
  EXPECT_FALSE(lumice::gui::CrystalRenderer::FaceFrontFacing(contact, back, eye));
  EXPECT_TRUE(lumice::gui::CrystalRenderer::EdgeFrontFacing(vertices, edge, front, eye));
  EXPECT_FALSE(lumice::gui::CrystalRenderer::EdgeFrontFacing(vertices, edge, back, eye));
  EXPECT_TRUE(lumice::gui::CrystalRenderer::EdgeFrontFacing(vertices, edge, silhouette, eye));
  EXPECT_FALSE(lumice::gui::CrystalRenderer::EdgeFrontFacing(vertices, edge, tangent, eye));
  // Rotate the whole crystal halfway around Y: the opposite normals now face the eye.
  model[0] = model[10] = -1;
  lumice::gui::CrystalRenderer::ComputeModelView(model, 1, camera, eye);
  EXPECT_FALSE(lumice::gui::CrystalRenderer::EdgeFrontFacing(vertices, edge, front, eye));
  EXPECT_TRUE(lumice::gui::CrystalRenderer::EdgeFrontFacing(vertices, edge, back, eye));
  // Perspective, not an orthographic normal-z test: an offset vertical face points
  // away from the eye despite a normal perpendicular to the viewing axis.
  Identity4x4(model);
  lumice::gui::CrystalRenderer::ComputeModelView(model, 1, camera, eye);
  const float offset[]{ 2, -1, 0, 2, 1, 0 };
  EXPECT_FALSE(lumice::gui::CrystalRenderer::EdgeFrontFacing(offset, edge, tangent, eye));
  eye[12] = -3;
  EXPECT_TRUE(lumice::gui::CrystalRenderer::EdgeFrontFacing(offset, edge, tangent, eye));
}

TEST(EulerPortrait, PoleColumnAndLowitzGeneratorsFollowTheEulerFactors) {
  namespace gui = lumice::gui;
  gui::AxisDist params[3]{ { gui::AxisDistType::kGauss, 0, 2 },
                           gui::kAzFullUniform,
                           { gui::AxisDistType::kGauss, 0, 0 } };
  auto dot = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
  auto plate = gui::ComputeEulerPortrait(params);
  EXPECT_TRUE(plate.polar);
  EXPECT_NEAR(dot(plate.generators[1].axis, plate.generators[2].axis), 1, 1e-6);
  params[0].mean = 90;
  auto column = gui::ComputeEulerPortrait(params);
  EXPECT_FALSE(column.polar);
  EXPECT_NEAR(dot(column.generators[1].axis, column.generators[2].axis), 0, 1e-6);
  EXPECT_EQ(column.generators[2].span_deg, 0);  // Locked Parry roll has no sweep.
  params[0] = { gui::AxisDistType::kGauss, 60, 40 };
  params[1].mean = 37;
  auto lowitz = gui::ComputeEulerPortrait(params);
  const auto& tilt = lowitz.generators[0];
  EXPECT_EQ(tilt.axis[1], 0);  // Mesh +y is world +z: the tilt axis is horizontal.
  // H3 is the local y long diagonal. R(roll=0) leaves it independent of zenith.
  // S maps local y to mesh -z, so read minus the third column of S R S^T.
  const float h3[]{ -lowitz.physical_rotation[8], -lowitz.physical_rotation[9], -lowitz.physical_rotation[10] };
  EXPECT_NEAR(std::abs(dot(h3, tilt.axis)), 1, 1e-6);
  for (const auto& g : lowitz.generators) {
    EXPECT_NEAR(dot(g.axis, g.axis), 1, 1e-6);
    EXPECT_NEAR(dot(g.radial, g.radial), 1, 1e-6);
    EXPECT_NEAR(dot(g.axis, g.radial), 0, 1e-6);
  }
}

TEST(EulerPortrait, GeneratorsMatchSignedFiniteDifferencesAtCompositePose) {
  namespace gui = lumice::gui;
  gui::AxisDist params[3]{ { gui::AxisDistType::kGauss, 53, 7 },
                           { gui::AxisDistType::kUniform, 31, 120 },
                           { gui::AxisDistType::kGauss, 23, 4 } };
  const auto portrait = gui::ComputeEulerPortrait(params);
  // Different mechanism: differentiate the full rotation of a generic point,
  // then compare with angular velocity cross rotated point, for each parameter.
  const float local[]{ 0.23f, -0.38f, 0.41f };
  auto transform = [&](const float* rotation, int row) {
    return rotation[row] * local[0] + rotation[4 + row] * local[1] + rotation[8 + row] * local[2];
  };
  float point[3];
  for (int row = 0; row < 3; ++row) {
    point[row] = transform(portrait.physical_rotation, row);
  }
  for (int i = 0; i < 3; ++i) {
    constexpr float kStepDeg = 0.05f;
    params[i].mean += kStepDeg;
    const auto plus = gui::ComputeEulerPortrait(params);
    params[i].mean -= 2 * kStepDeg;
    const auto minus = gui::ComputeEulerPortrait(params);
    params[i].mean += kStepDeg;
    const auto* w = portrait.generators[i].axis;
    const float velocity[]{ w[1] * point[2] - w[2] * point[1], w[2] * point[0] - w[0] * point[2],
                            w[0] * point[1] - w[1] * point[0] };
    for (int row = 0; row < 3; ++row) {
      EXPECT_NEAR((transform(plus.physical_rotation, row) - transform(minus.physical_rotation, row)) /
                      (2 * kStepDeg * gui::CrystalRenderer::kDeg2Rad),
                  velocity[row], 2e-4);
    }
  }
}

TEST(EulerPortrait, RepresentativePosesKeepTheSwingCenteredOnTheTrueMean) {
  namespace gui = lumice::gui;
  gui::AxisDist params[3]{ { gui::AxisDistType::kGauss, 0, 1 },
                           gui::kAzFullUniform,
                           { gui::AxisDistType::kGauss, 0, 1 } };
  const auto plate = gui::ComputeEulerPortrait(params);
  EXPECT_NEAR(plate.physical_rotation[5], 1, 1e-6);
  params[0].std = 40;
  const auto lowitz = gui::ComputeEulerPortrait(params);
  EXPECT_NEAR(lowitz.physical_rotation[5], std::cos(40 * gui::CrystalRenderer::kDeg2Rad), 1e-6);
  EXPECT_EQ(lowitz.generators[0].span_deg, 80);
  // Zenith radial is the true mean c axis, not the tilted display c axis.
  EXPECT_NEAR(lowitz.generators[0].radial[0], 0, 1e-6);
  EXPECT_NEAR(lowitz.generators[0].radial[1], 1, 1e-6);
  for (float spread : { 3.0f, 3.001f, 4.0f, 6.0f, 20.0f, 60.0f }) {
    params[0].std = spread;
    const auto p = gui::ComputeEulerPortrait(params);
    const float tilt = std::acos(std::clamp(p.physical_rotation[5], -1.0f, 1.0f)) / gui::CrystalRenderer::kDeg2Rad;
    EXPECT_GE(tilt, 0);
    EXPECT_LE(tilt, std::min(spread, 45.0f) + 1e-4f);
  }
  params[0] = { gui::AxisDistType::kGauss, 90, 1 };
  const auto parry = gui::ComputeEulerPortrait(params);
  params[2] = gui::kRollFreeUniform;
  const auto column = gui::ComputeEulerPortrait(params);
  EXPECT_NEAR(parry.physical_rotation[10], -1, 1e-6);  // Local prism side normal stays horizontal.
  EXPECT_NEAR(column.physical_rotation[10], -std::cos(22 * gui::CrystalRenderer::kDeg2Rad), 1e-6);
  EXPECT_NE(std::memcmp(column.physical_rotation, parry.physical_rotation, sizeof column.physical_rotation), 0);
  params[0] = gui::kAzFullUniform;
  const auto random = gui::ComputeEulerPortrait(params);
  EXPECT_TRUE(random.isotropic);
  float isometric[16];
  gui::DefaultPreviewRotation(gui::AxisPreset::kRandom, nullptr, isometric);
  EXPECT_EQ(std::memcmp(isometric, random.physical_rotation, sizeof isometric), 0);
}

TEST(EulerPortrait, ShapeAdaptiveGeometryUsesConvexExitsRatherThanBoundingRadius) {
  namespace gui = lumice::gui;
  float rotation[16];
  Identity4x4(rotation);
  const float vertical[]{ 0, 1, 0 }, horizontal[]{ 1, 0, 0 };
  for (float height : { 0.25f, 3.5f, 1.0f }) {
    SCOPED_TRACE(height);
    gui::CrystalConfig config;
    config.height.center = height;
    LUMICE_CrystalMesh mesh{};
    if (!gui::BuildCrystalMeshData(config, gui::kPreviewFixedSampleSeed, &mesh)) {
      ADD_FAILURE() << "prism mesh failed at height " << height;
      continue;
    }
    const auto axial = gui::ComputeAxisGizmoGeometry(mesh, rotation, vertical, 0.18f);
    const auto transverse = gui::ComputeAxisGizmoGeometry(mesh, rotation, horizontal, 0.15f);
    // Independent vertex extrema: for these centered regular prisms, an axial
    // ray hits a basal face, while x hits the midpoint of a prism face.
    float top = 0, right = 0, radial = 0;
    for (int v = 0; v < mesh.vertex_count; ++v) {
      const float* p = mesh.vertices + 3 * v;
      top = std::max(top, p[1]);
      right = std::max(right, p[0]);
      radial = std::max(radial, std::hypot(p[0], p[2]));
    }
    EXPECT_NEAR(axial.exit_pos, top, 1e-6);
    EXPECT_NEAR(axial.exit_neg, top, 1e-6);
    EXPECT_NEAR(transverse.exit_pos, right, 1e-6);
    EXPECT_NEAR(axial.radius, std::clamp(radial + 0.18f, 0.36f, 0.88f), 1e-6);
    EXPECT_NE(axial.exit_pos, transverse.exit_pos);
    // Rotate mesh AND query: distances and perpendicular radii cannot change.
    const float rotated_axis[]{ 1, 0, 0 };
    gui::DefaultPreviewRotation(gui::AxisPreset::kColumn, nullptr, rotation);
    const auto rotated = gui::ComputeAxisGizmoGeometry(mesh, rotation, rotated_axis, 0.18f);
    EXPECT_NEAR(rotated.exit_pos, axial.exit_pos, 1e-6);
    EXPECT_NEAR(rotated.radius, axial.radius, 1e-6);
    Identity4x4(rotation);
  }
  // A convex asymmetric pyramid has independent positive/negative ray exits.
  gui::CrystalConfig pyramid;
  pyramid.type = gui::CrystalType::kPyramid;
  pyramid.prism_h.center = 0.6f;
  pyramid.upper_h.center = 0.8f;
  pyramid.lower_h.center = 0.2f;
  LUMICE_CrystalMesh mesh{};
  ASSERT_TRUE(gui::BuildCrystalMeshData(pyramid, gui::kPreviewFixedSampleSeed, &mesh));
  const auto geometry = gui::ComputeAxisGizmoGeometry(mesh, rotation, vertical, 0.14f);
  EXPECT_GT(geometry.exit_pos, geometry.exit_neg);
  // Pin both exits to the convex half-space envelope, independently using
  // line/triangle intersections rather than the production normal reduction.
  for (int side : { -1, 1 }) {
    double hit = 100;
    for (int t = 0; t < mesh.triangle_count; ++t) {
      const float* a = mesh.vertices + mesh.triangles[t * 3] * 3;
      const float* b = mesh.vertices + mesh.triangles[t * 3 + 1] * 3;
      const float* c = mesh.vertices + mesh.triangles[t * 3 + 2] * 3;
      const double det = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
      if (std::abs(det) < 1e-10) {
        continue;
      }
      const double u = ((b[2] - c[2]) * -c[0] + (c[0] - b[0]) * -c[2]) / det;
      const double v = ((c[2] - a[2]) * -c[0] + (a[0] - c[0]) * -c[2]) / det;
      if (u >= -1e-6 && v >= -1e-6 && u + v <= 1 + 1e-6) {
        const double distance = side * (u * a[1] + v * b[1] + (1 - u - v) * c[1]);
        if (distance > 0) {
          hit = std::min(hit, distance);
        }
      }
    }
    EXPECT_NEAR(side > 0 ? geometry.exit_pos : geometry.exit_neg, hit, 1e-6);
  }
}

TEST(EulerPortrait, SpansAreContinuousAcrossFamilyThresholdsAndPoseUsesLiveMeans) {
  namespace gui = lumice::gui;
  gui::AxisDist params[3]{ { gui::AxisDistType::kGauss, 90, 1 }, gui::kAzFullUniform, gui::kRollFreeUniform };
  const auto initial = gui::ComputeEulerPortrait(params);
  for (float spread : { 0.0f, 0.001f, 9.9f, 10.0f, 10.1f, 14.9f, 15.0f, 15.1f, 40.0f, 100.0f }) {
    params[0].std = spread;
    const auto p = gui::ComputeEulerPortrait(params);
    EXPECT_FLOAT_EQ(p.generators[0].span_deg, std::min(2 * spread, 180.0f));
    EXPECT_EQ(std::memcmp(initial.physical_rotation, p.physical_rotation, sizeof p.physical_rotation), 0);
    params[0].type = gui::AxisDistType::kUniform;
    EXPECT_FLOAT_EQ(gui::ComputeEulerPortrait(params).generators[0].span_deg, spread);
    params[0].type = gui::AxisDistType::kGauss;
  }
  EXPECT_FLOAT_EQ(initial.generators[1].span_deg, 360);
  EXPECT_FLOAT_EQ(initial.generators[2].span_deg, 360);
  params[0].mean = 55;
  EXPECT_NE(std::memcmp(initial.physical_rotation, gui::ComputeEulerPortrait(params).physical_rotation,
                        sizeof initial.physical_rotation),
            0);
  params[0] = gui::kAzFullUniform;
  EXPECT_TRUE(gui::ComputeEulerPortrait(params).isotropic);
}
