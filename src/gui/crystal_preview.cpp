#include "gui/crystal_preview.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "gui/app.hpp"
#include "gui/face_number_overlay.hpp"
#include "gui/gui_constants.hpp"
#include "gui/gui_state.hpp"
#include "gui/theme.hpp"
#include "lumice_base.h"
#include "lumice_editor.h"
#include "lumice_scene.h"

namespace lumice::gui {

// ----- Modal Singleton State Inventory (multi-instance refactor entry point) -----
// All file-scope state below is scoped to the single active edit modal. If the
// project grows to support multi-instance preview, every variable here needs
// to move into a per-instance context struct.
//   g_crystal_rotation / g_crystal_zoom / g_crystal_style  — trackball controls
//   g_crystal_mesh_hash                                    — upload-skip hash
//   g_last_mesh / g_last_mesh_valid                        — cached mesh for overlay

// Crystal preview trackball state
float g_crystal_rotation[16] = {
  1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1,
};
float g_crystal_zoom = kDefaultCrystalZoom;
int g_crystal_style = GuiState{}.entry_edit_preview_style;
int g_crystal_mesh_hash = 0;  // Hash of crystal params for change detection

void InitializeCrystalPreviewSession(const GuiState& startup_state) {
  g_crystal_style = startup_state.entry_edit_preview_style;
}

// Cached mesh copy consumed by face-number overlay.
// vertices/edge_face_normals are already Y-Z swapped + AABB normalized
// (BuildCrystalMeshData modifies them in-place before returning).
static LUMICE_CrystalMesh g_last_mesh{};
static bool g_last_mesh_valid = false;

// Salt bases for CrystalParamHash's ten ShapeDist fields (height/prism_h/upper_h/lower_h then the
// six face_distance entries) and the two single-slot alpha salts. This is the single source both
// the hash_shape() call sites below and HashSaltSlotsAreDistinct's compile-time proof read from —
// two independently hand-typed copies of the same literals could drift out of sync (e.g. a call
// site's salt changed without updating the proof's copy) while the assert keeps compiling green,
// silently certifying a layout that is no longer the one actually hashed.
constexpr int kShapeSaltBaseCount = 10;
constexpr int kShapeSaltBases[kShapeSaltBaseCount] = { 31, 37, 43, 49, 59, 63, 67, 71, 75, 79 };
constexpr int kAlphaSaltCount = 2;
constexpr int kAlphaSalts[kAlphaSaltCount] = { 55, 57 };  // upper_alpha / lower_alpha

int CrystalParamHash(const CrystalConfig& c) {
  // Simple hash to detect parameter changes. All arithmetic runs in the uint32_t domain:
  // hash_float reads the raw float bit pattern, which spans the whole int32 range (1.0f ->
  // 0x3F800000 = 1065353216), so multiplying it against a salt in int arithmetic is
  // deterministic signed-integer-overflow UB (UBSan flags it on default parameters). uint32_t
  // multiplication is defined for every input, and an overflowing two's-complement int multiply
  // de facto wraps to the same low 32 bits on every supported compiler, so the value produced
  // here is bit-identical to the pre-migration de-facto one: consumers see no cache
  // invalidation, and the g_crystal_mesh_hash -1 sentinel is untouched. The single
  // uint32_t -> int narrowing happens at the return — implementation-defined until C++20,
  // two's-complement (mod 2^32) on all compilers this repo builds with.
  uint32_t h = static_cast<uint32_t>(static_cast<int>(c.type));
  auto hash_float = [](float f) -> uint32_t {
    static_assert(sizeof(float) == sizeof(uint32_t), "bit-pattern hash assumes 32-bit float");
    uint32_t u;
    std::memcpy(&u, &f, sizeof(u));
    return u;
  };
  // Each shape field is a ShapeDist: hash all three components ({type, center, spread}) so a change
  // to the distribution type or spread (not just the center) is detected and re-uploads the mesh.
  // A ShapeDist occupies four consecutive salt slots: type/center/spread plus sync_group. The
  // group MUST be hashed — changing only the grouping changes the geometry (synced scalars share
  // one draw), and a hash blind to it leaves the stale mesh on screen, which reads as "the feature
  // does not work" rather than as a caching bug.
  auto hash_shape = [&](const ShapeDist& d, uint32_t salt) -> uint32_t {
    uint32_t hh = static_cast<uint32_t>(static_cast<int>(d.type)) * salt;
    hh ^= hash_float(d.center) * (salt + 1);
    hh ^= hash_float(d.spread) * (salt + 2);
    hh ^= static_cast<uint32_t>(d.sync_group) * (salt + 3);
    return hh;
  };
  // Salts are spaced ≥4 apart because each ShapeDist consumes four consecutive slots. They were
  // 31/37/41/43 + 47/53 while a ShapeDist was three slots wide; at four, 41's block would have
  // swallowed lower_h's 43. See HashSaltSlotsAreDistinct below — the assertion, not this comment,
  // is what keeps the property true.
  h ^= hash_shape(c.height, kShapeSaltBases[0]);
  h ^= hash_shape(c.prism_h, kShapeSaltBases[1]);
  h ^= hash_shape(c.upper_h, kShapeSaltBases[2]);
  h ^= hash_shape(c.lower_h, kShapeSaltBases[3]);
  h ^= hash_float(c.upper_alpha) * kAlphaSalts[0];
  h ^= hash_float(c.lower_alpha) * kAlphaSalts[1];
  for (int i = 0; i < 6; i++) {
    // Stride 4, not 3: each ShapeDist now spans salt..salt+3, so a stride of 3 would give face i's
    // sync_group slot the same multiplier as face i+1's type slot, letting two changes cancel.
    h ^= hash_shape(c.face_distance[i], kShapeSaltBases[4 + i]);
  }
  return static_cast<int>(h);
}

// Compile-time proof of the property CrystalParamHash relies on: no two slots share a multiplier.
// Reads kShapeSaltBases/kAlphaSalts directly (the same constants the hash_shape call sites above
// use) rather than a second hand-typed copy, so the proof cannot silently drift from what is
// actually hashed. The slots in use are each ShapeDist base's base..base+3 (ten of them: the four
// isolated scalars plus the six face_distance blocks) and the two single-slot alpha salts.
constexpr bool HashSaltSlotsAreDistinct() {
  constexpr int kSlotCount = kShapeSaltBaseCount * 4 + kAlphaSaltCount;
  int slots[kSlotCount] = {};
  int n = 0;
  for (int base : kShapeSaltBases) {
    for (int k = 0; k < 4; k++) {
      slots[n++] = base + k;
    }
  }
  for (int salt : kAlphaSalts) {
    slots[n++] = salt;
  }
  for (int i = 0; i < kSlotCount; i++) {
    for (int j = i + 1; j < kSlotCount; j++) {
      if (slots[i] == slots[j]) {
        return false;
      }
    }
  }
  return true;
}
static_assert(HashSaltSlotsAreDistinct(),
              "CrystalParamHash salt slots collide; two fields would share a multiplier and could cancel");

bool HasActiveShapeRandomization(const CrystalConfig& c) {
  auto is_random = [](const ShapeDist& d) { return d.type != ShapeDistType::kNoRandom; };
  // Only the height-family fields the current type actually consumes (mirrors BuildCrystalMeshData's
  // type branch); face_distance is consumed by both types.
  if (c.type == CrystalType::kPrism) {
    if (is_random(c.height)) {
      return true;
    }
  } else {
    if (is_random(c.prism_h) || is_random(c.upper_h) || is_random(c.lower_h)) {
      return true;
    }
  }
  for (const auto& fd : c.face_distance) {
    if (is_random(fd)) {
      return true;
    }
  }
  return false;
}

void ResetCrystalViewToRepresentative() {
  std::memset(g_crystal_rotation, 0, sizeof(g_crystal_rotation));
  g_crystal_rotation[0] = g_crystal_rotation[5] = g_crystal_rotation[10] = g_crystal_rotation[15] = 1;
  g_crystal_zoom = kDefaultCrystalZoom;
}

void ComposeCrystalPreviewRotation(const float observation[16], const float physical[16], float out[16]) {
  float result[16]{};
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row) {
      for (int k = 0; k < 4; ++k) {
        result[col * 4 + row] += observation[k * 4 + row] * physical[col * 4 + k];
      }
    }
  }
  std::memcpy(out, result, sizeof(result));
}

EulerPortrait ComputeEulerPortrait(const AxisDist params[3]) {
  EulerPortrait result;
  // Full isotropic input has no distinguished pose. Unlike the family classifier,
  // this sentinel does not use tolerance bands or inspect a sticky preset label.
  result.isotropic = std::all_of(params, params + 3,
                                 [](const AxisDist& d) { return d.type == AxisDistType::kUniform && d.std >= 360.0f; });
  if (result.isotropic) {
    DefaultPreviewRotation(AxisPreset::kRandom, nullptr, result.physical_rotation);
    return result;
  }
  float core[16];
  ChainRotationToMatrix(params[1].mean, params[0].mean, params[2].mean, core);
  ApplyMeshSwapWrap(core, result.physical_rotation);
  const float a = (params[1].mean - 180.0f) * CrystalRenderer::kDeg2Rad;
  const float sa = std::sin(a), ca = std::cos(a);
  // dR/dzen * R^T = [Rz(a) (-ey)]x, dR/droll * R^T = [R ez]x.
  // S(x,y,z)=(x,z,-y) converts world vectors to the same frame as the mesh.
  result.generators[0] = { { sa, 0, ca }, { core[8], core[10], -core[9] }, 0 };
  result.generators[1] = { { 0, 1, 0 }, { ca, 0, -sa }, 0 };
  result.generators[2] = { { core[8], core[10], -core[9] }, { core[0], core[2], -core[1] }, 0 };
  result.polar = std::abs(std::sin(params[0].mean * CrystalRenderer::kDeg2Rad)) < 1e-4f;
  for (int i = 0; i < 3; ++i) {
    const auto& d = params[i];
    // Uniform's spread is its total width; Zigzag's is its amplitude.
    // Laplacian uses a characteristic ±scale portrait, not a probability support.
    const float width = (d.type == AxisDistType::kUniform ? 1.0f : 2.0f) * std::max(0.0f, d.std);
    result.generators[i].soft = d.type != AxisDistType::kUniform;
    result.generators[i].span_deg = std::min(width, d.type == AxisDistType::kUniform ? 360.0f : 180.0f);
  }
  return result;
}

static AxisGizmoSnapshot g_axis_gizmo_snapshot;
static AxisGizmoFocus g_axis_gizmo_focus = AxisGizmoFocus::kNone;
static int g_axis_gizmo_focus_frame = -1;

void SetAxisGizmoFocus(AxisGizmoFocus focus) {
  g_axis_gizmo_focus = focus;
  g_axis_gizmo_focus_frame = ImGui::GetFrameCount();
}

const AxisGizmoSnapshot& GetLastAxisGizmoSnapshot() {
  return g_axis_gizmo_snapshot;
}

void ResetAxisGizmoSnapshot() {
  g_axis_gizmo_snapshot = {};
  g_axis_gizmo_focus = AxisGizmoFocus::kNone;
  g_axis_gizmo_focus_frame = -1;
}

namespace {

// Convex face half-spaces in eye coordinates. A segment from the eye to an
// annotation point is hidden if it enters the crystal before reaching the point.
struct GizmoOccluder {
  double normals[kMaxFaceLabels][3]{};
  double offsets[kMaxFaceLabels]{};
  int count = 0;

  bool Hides(const float eye[3]) const {
    if (count == 0) {
      return false;
    }
    double enter = 0, exit = 1;
    for (int i = 0; i < count; ++i) {
      const double slope = normals[i][0] * eye[0] + normals[i][1] * eye[1] + normals[i][2] * eye[2];
      // Unit normals, normalized mesh; this is a distance tolerance, not an area test.
      if (std::abs(slope) < 1e-8) {
        if (offsets[i] < -1e-8) {
          return false;
        }
      } else if (slope < 0) {
        enter = std::max(enter, offsets[i] / slope);
      } else {
        exit = std::min(exit, offsets[i] / slope);
      }
      if (enter > exit) {
        return false;
      }
    }
    return enter < 1 - 1e-5 && exit > 0;
  }
};

GizmoOccluder MakeGizmoOccluder(const LUMICE_CrystalMesh* mesh, const float model_view[16]) {
  GizmoOccluder result;
  if (!mesh) {
    return result;
  }
  FaceLabel faces[kMaxFaceLabels];
  result.count = AggregateFaceLabelsFromTopology(
      mesh->vertices, mesh->vertex_count, mesh->face_count, mesh->face_numbers_by_face, mesh->face_vtx_offsets,
      mesh->face_vtx_counts, mesh->face_vtx_pool, mesh->face_normals, faces, kMaxFaceLabels);
  for (int i = 0; i < result.count; ++i) {
    for (int row = 0; row < 3; ++row) {
      double point = model_view[12 + row];
      for (int col = 0; col < 3; ++col) {
        result.normals[i][row] += model_view[col * 4 + row] * faces[i].display_normal[col];
        point += model_view[col * 4 + row] * faces[i].display_center[col];
      }
      result.offsets[i] += result.normals[i][row] * point;
    }
  }
  return result;
}

}  // namespace

void DrawAxisGizmo(const EulerPortrait& portrait, const float observation[16], float zoom,
                   const LUMICE_CrystalMesh* mesh, ImVec2 image_pos, ImVec2 image_size, ImDrawList* ink) {
  auto& snapshot = g_axis_gizmo_snapshot;
  snapshot = {};
  snapshot.submitted = true;
  snapshot.portrait = portrait;
  std::memcpy(snapshot.observation, observation, sizeof(snapshot.observation));
  ComposeCrystalPreviewRotation(observation, portrait.physical_rotation, snapshot.render_rotation);
  // The preview pane precedes the controls in immediate-mode layout. Consume
  // only the last submitted frame's row focus; never retain it across hidden tabs.
  snapshot.highlight =
      g_axis_gizmo_focus_frame >= ImGui::GetFrameCount() - 1 ? g_axis_gizmo_focus : AxisGizmoFocus::kNone;
  float mvp[16], world_eye[16], crystal_eye[16];
  CrystalRenderer::ComputeMvp(observation, zoom, static_cast<int>(image_size.x), static_cast<int>(image_size.y), mvp);
  CrystalRenderer::ComputeModelView(observation, zoom, nullptr, world_eye);
  CrystalRenderer::ComputeModelView(snapshot.render_rotation, zoom, nullptr, crystal_eye);
  const auto occluder = MakeGizmoOccluder(mesh, crystal_eye);
  ink->PushClipRect(image_pos, ImVec2(image_pos.x + image_size.x, image_pos.y + image_size.y), true);
  auto segment = [&](const float a[3], const float b[3], int generator, float alpha, bool focused, int step) {
    ImVec2 x, y;
    if (!ProjectCrystalPointToImage(a, mvp, image_pos, image_size, &x) ||
        !ProjectCrystalPointToImage(b, mvp, image_pos, image_size, &y)) {
      return;
    }
    float eye[3]{};
    for (int row = 0; row < 3; ++row) {
      eye[row] = world_eye[12 + row];
      for (int col = 0; col < 3; ++col) {
        eye[row] += world_eye[col * 4 + row] * (a[col] + b[col]) * 0.5f;
      }
    }
    const bool occluded = occluder.Hides(eye);
    const bool rear = eye[2] < world_eye[14];
    if (generator >= 0) {
      ++(occluded ? snapshot.occluded_segments[generator] :
         rear     ? snapshot.rear_segments[generator] :
                    snapshot.foreground_segments[generator]);
    }
    const bool hidden = rear || occluded;
    // Even behind the crystal retain a quiet dashed hint, never front-strength ink.
    if (!hidden || step % 3 != 2) {
      const auto color =
          ImGui::GetColorU32(focused ? ImGuiCol_CheckMark : ImGuiCol_TextDisabled, alpha * (hidden ? 0.28f : 1.0f));
      ink->AddLine(x, y, color, UiPx(focused ? 1.6f : 1.0f));
    }
  };
  auto arc = [&](const EulerGenerator& g, float radius, float span, int index, float alpha, bool focused) {
    float tangent[3] = { g.axis[1] * g.radial[2] - g.axis[2] * g.radial[1],
                         g.axis[2] * g.radial[0] - g.axis[0] * g.radial[2],
                         g.axis[0] * g.radial[1] - g.axis[1] * g.radial[0] };
    // Short swings must not stack 120 subpixel AA strokes on the same pixels.
    const int steps = std::max(1, static_cast<int>(std::ceil(span / 3.0f)));
    float previous[3]{};
    for (int step = 0; step <= steps; ++step) {
      const float angle = (static_cast<float>(step) / steps - 0.5f) * span * CrystalRenderer::kDeg2Rad;
      float point[3];
      for (int j = 0; j < 3; ++j) {
        point[j] = radius * (std::cos(angle) * g.radial[j] + std::sin(angle) * tangent[j]);
      }
      if (step > 0) {
        const float fade =
            g.soft ? 0.35f + 0.65f * std::sin((static_cast<float>(step) - 0.5f) / steps * 3.14159265f) : 1.0f;
        segment(previous, point, index, alpha * fade, focused, step);
      }
      std::memcpy(previous, point, sizeof(point));
    }
  };
  const EulerGenerator horizon{ { 0, 1, 0 }, { 1, 0, 0 }, 360 };
  arc(horizon, 0.68f, 360, -1, 0.42f, false);
  for (int step = 0; step < 12; ++step) {
    const float a[3]{ 0, step * 0.82f / 12, 0 }, b[3]{ 0, (step + 1) * 0.82f / 12, 0 };
    segment(a, b, -1, 0.35f, false, step);
  }
  if (!portrait.isotropic) {
    for (int i = 0; i < 3; ++i) {
      const auto& g = portrait.generators[i];
      const bool focused = snapshot.highlight == static_cast<AxisGizmoFocus>(i);
      // At a pole the azimuth/roll line is one geometric object. Keep the
      // distinct distribution radii, but do not overprint two identical axes.
      const bool axis_visible = (g.span_deg > 1e-4f || focused) && !(i == 2 && portrait.polar && !focused);
      snapshot.generator_present[i] = g.span_deg > 1e-4f || focused;
      const float alpha = focused ? 1.0f : snapshot.highlight == AxisGizmoFocus::kNone ? 0.55f : 0.22f;
      if (g.span_deg > 1e-4f) {
        constexpr float kRadii[]{ 0.60f, 0.68f, 0.75f };
        arc(g, kRadii[i], g.span_deg, i, alpha, focused);
      }
      if (axis_visible) {
        // Subdivide the line as well, so its hidden half cannot overprint the mesh.
        for (int step = 0; step < 24; ++step) {
          float a[3], b[3];
          for (int j = 0; j < 3; ++j) {
            a[j] = g.axis[j] * (-0.82f + step * 1.64f / 24);
            b[j] = g.axis[j] * (-0.82f + (step + 1) * 1.64f / 24);
          }
          segment(a, b, i, alpha * 0.8f, focused, step);
        }
      }
    }
  }
  ink->PopClipRect();
}

// Drag left-multiplies observation O in the swapped world frame. This rotates
// mesh and world references together; it never changes physical pose R.
// Mesh +y is world +z (horizontal drag), mesh +x is camera-right (vertical drag).
void ApplyTrackballRotation(float dx, float dy) {
  float mag = std::sqrt(dx * dx + dy * dy);
  if (mag < 1e-4f) {
    return;  // ~ angle < 1e-6f under the 0.01 sensitivity scale
  }
  float ax = dy / mag;  // mesh +x component (= world +x, camera-right)
  float ay = dx / mag;  // mesh +y component (= world +z, vertical spin axis)
  float az = 0.0f;      // mesh +z (= world -y, camera-forward) — no roll
  float angle = mag * 0.01f;

  float ca = std::cos(angle);
  float sa = std::sin(angle);

  // Rodrigues rotation matrix (column-major)
  float r[16] = {};
  r[0] = ca + ax * ax * (1 - ca);
  r[1] = ay * ax * (1 - ca) + az * sa;
  r[2] = az * ax * (1 - ca) - ay * sa;
  r[4] = ax * ay * (1 - ca) - az * sa;
  r[5] = ca + ay * ay * (1 - ca);
  r[6] = az * ay * (1 - ca) + ax * sa;
  r[8] = ax * az * (1 - ca) + ay * sa;
  r[9] = ay * az * (1 - ca) - ax * sa;
  r[10] = ca + az * az * (1 - ca);
  r[15] = 1.0f;

  // O = incremental observation * O.
  float tmp[16];
  for (int i = 0; i < 4; i++) {
    for (int j = 0; j < 4; j++) {
      float sum = 0.0f;
      for (int k = 0; k < 4; k++) {
        sum += r[i + k * 4] * g_crystal_rotation[k + j * 4];
      }
      tmp[i + j * 4] = sum;
    }
  }
  std::memcpy(g_crystal_rotation, tmp, sizeof(g_crystal_rotation));
}

bool BuildCrystalMeshData(const CrystalConfig& cr, unsigned long long sample_seed, LUMICE_CrystalMesh* out) {
  // Preview and simulation now share the same LUMICE_CrystalParam: build it straight from the GUI
  // config (no stringify → no %.4f precision divergence). Shape fields are first-class ShapeDist,
  // mapped through ToLumiceDistribution so a randomized shape drives the preview mesh exactly as it
  // drives the simulator (given the same sample_seed). The axis fields are irrelevant to the
  // local-frame mesh and left zero-initialized.
  LUMICE_CrystalParam param{};
  param.type = (cr.type == CrystalType::kPrism) ? 0 : 1;
  if (cr.type == CrystalType::kPrism) {
    param.height = ToLumiceDistribution(cr.height);
  } else {
    param.prism_h = ToLumiceDistribution(cr.prism_h);
    param.upper_h = ToLumiceDistribution(cr.upper_h);
    param.lower_h = ToLumiceDistribution(cr.lower_h);
    param.upper_wedge_angle = cr.upper_alpha;  // bare float, not a distribution
    param.lower_wedge_angle = cr.lower_alpha;
  }
  for (int i = 0; i < 6; i++) {
    param.face_distance[i] = ToLumiceDistribution(cr.face_distance[i]);
  }
  // Sync groups (v4.13) via the same shared translation the commit path uses (file_io.cpp's
  // FillCrystalParam). Filled for both types — the slots the current type does not use are
  // dropped by core's canonicalization, and sharing one function is what guarantees the preview
  // and the simulation see the same crystal.
  FillSyncGroupArray(cr, param.sync_group);

  *out = {};
  if (LUMICE_GetCrystalMesh(&param, sample_seed, out) != LUMICE_OK) {
    return false;
  }

  // Y-Z swap: convert from core coordinate system to OpenGL view
  for (int vi = 0; vi < out->vertex_count; vi++) {
    float y = out->vertices[vi * 3 + 1];
    float z = out->vertices[vi * 3 + 2];
    out->vertices[vi * 3 + 1] = z;
    out->vertices[vi * 3 + 2] = -y;
  }
  for (int ei = 0; ei < out->edge_count; ei++) {
    for (int side = 0; side < 2; side++) {
      float* n = &out->edge_face_normals[ei * 6 + side * 3];
      float ny = n[1];
      float nz = n[2];
      n[1] = nz;
      n[2] = -ny;
    }
  }
  // Same Y-Z swap for per-face unit normals so face_number_overlay.cpp reads
  // them in the same GL frame as `vertices` (both feed into ProjectLabelToScreen
  // together — mixed frames flip front/back on the fixed 90° offset).
  for (int fi = 0; fi < out->face_count; fi++) {
    float* n = &out->face_normals[fi * 3];
    float ny = n[1];
    float nz = n[2];
    n[1] = nz;
    n[2] = -ny;
  }

  // AABB normalization: scale to fit unit cube
  if (out->vertex_count > 0) {
    float min_x = out->vertices[0], max_x = out->vertices[0];
    float min_y = out->vertices[1], max_y = out->vertices[1];
    float min_z = out->vertices[2], max_z = out->vertices[2];
    for (int vi = 1; vi < out->vertex_count; vi++) {
      float x = out->vertices[vi * 3];
      float y = out->vertices[vi * 3 + 1];
      float z = out->vertices[vi * 3 + 2];
      min_x = std::min(min_x, x);
      max_x = std::max(max_x, x);
      min_y = std::min(min_y, y);
      max_y = std::max(max_y, y);
      min_z = std::min(min_z, z);
      max_z = std::max(max_z, z);
    }
    float extent = std::max({ max_x - min_x, max_y - min_y, max_z - min_z });
    if (extent > 1e-6f) {
      float scale = 1.0f / extent;
      for (int vi = 0; vi < out->vertex_count; vi++) {
        out->vertices[vi * 3] *= scale;
        out->vertices[vi * 3 + 1] *= scale;
        out->vertices[vi * 3 + 2] *= scale;
      }
    }
  }

  return true;
}

int BuildAndUploadCrystalMesh(const CrystalConfig& cr, unsigned long long sample_seed) {
  LUMICE_CrystalMesh mesh{};
  if (!BuildCrystalMeshData(cr, sample_seed, &mesh)) {
    return 0;
  }

  g_crystal_renderer.UpdateMesh(mesh.vertices, mesh.vertex_count, mesh.edges, mesh.edge_count, mesh.triangles,
                                mesh.triangle_count, mesh.edge_face_normals);
  g_last_mesh = mesh;
  g_last_mesh_valid = true;
  return CrystalParamHash(cr);
}

const LUMICE_CrystalMesh* GetLastCrystalMesh() {
  return g_last_mesh_valid ? &g_last_mesh : nullptr;
}

void ResetLastCrystalMesh() {
  g_last_mesh_valid = false;
  g_last_mesh = {};
}

}  // namespace lumice::gui
