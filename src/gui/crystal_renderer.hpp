#ifndef LUMICE_GUI_CRYSTAL_RENDERER_HPP
#define LUMICE_GUI_CRYSTAL_RENDERER_HPP

#include <cstdint>
#include <vector>

namespace lumice::gui {

enum class CrystalStyle { kWireframe, kHiddenLine, kXRay, kShaded };

inline const char* const kCrystalStyleNames[] = { "Wireframe", "Hidden Line", "X-Ray", "Shaded" };
constexpr int kCrystalStyleCount = 4;
static_assert(sizeof(kCrystalStyleNames) / sizeof(kCrystalStyleNames[0]) == kCrystalStyleCount,
              "kCrystalStyleNames length must match kCrystalStyleCount");

class CrystalRenderer {
 public:
  bool Init(int width, int height);
  void Destroy();

  // Update mesh data from LUMICE_CrystalMesh fields
  void UpdateMesh(const float* vertices, int vertex_count, const int* edges, int edge_count, const int* triangles,
                  int triangle_count, const float* edge_face_normals);

  // Legacy meshes use BuildCrystalMeshData's y-up frame and the fixed camera tilt.
  // An optional column-major view rotation instead accepts any self-consistent scene frame;
  // projection, eye-space edge classification and face shading all consume that same view.
  void Render(const float rotation[16], float zoom, CrystalStyle style, const float* view_rotation = nullptr);

  // Shared camera constants: ComputeMvp and Render must agree on FOV / near-
  // far distances so the face-number overlay aligns pixel-for-pixel with the
  // GL-rendered crystal.
  static constexpr float kFovDeg = 30.0f;
  static constexpr float kDeg2Rad = 3.14159265358979323846f / 180.0f;

  // Camera-to-origin distance used by both the MVP and the eye-space edge
  // classification in Render(). Derived from zoom so overlay and renderer
  // share a single source of truth.
  static float ComputeDist(float zoom);

  // The camera's near-plane distance for `zoom`: the far side of the stand-off
  // band (dist - 10), floored at 0.1. ComputeMvp builds the frustum with it and
  // the ray-trace overlay clips its primitives against the same plane — one
  // formula, two consumers.
  static float ComputeNearPlane(float zoom);

  // Build the same MVP matrix (column-major) used inside Render().
  // Exposed so overlays can project CPU-side points to the identical screen
  // coordinates; changing this function must keep Render's internal use in sync.
  static void ComputeMvp(const float rotation[16], float zoom, int width, int height, float out_mvp[16],
                         const float* view_rotation = nullptr);

  // Compose the model → eye rotation used for eye-space front/back classification.
  // out_m_eye = V_rot(Rx(+kCameraTiltDeg)) · model_rotation (3×3 rotation part;
  // translation left at 0, homogeneous slot at 1). Both Render() (edge cull)
  // and face_number_overlay's ProjectLabelToScreen must use this same matrix —
  // using the raw model_rotation drops the fixed camera tilt and mislabels
  // faces near the horizon.
  static void ComputeEyeRotation(const float model_rotation[16], float out_m_eye[16]);

  // Pure camera/edge math shared with draw-list views; model is a rotation plus uniform scale.
  static void ComputeModelView(const float model[16], float zoom, const float* view_rotation, float out[16]);
  static bool FaceFrontFacing(const float point[3], const float normal[3], const float model_view[16]);
  static bool EdgeFrontFacing(const float* vertices, const int* edge, const float* face_normals,
                              const float model_view[16]);

  // Get the rendered texture ID for ImGui::Image()
  uintptr_t GetTextureId() const;

  int Width() const { return width_; }
  int Height() const { return height_; }
  // Consumption witness: the model argument of the most recent Render call.
  const float* LastRenderRotation() const { return last_render_rotation_; }

 private:
  int width_ = 0;
  int height_ = 0;
  float last_render_rotation_[16]{};

  // MSAA FBO
  unsigned int fbo_ = 0;
  unsigned int ms_color_rb_ = 0;
  unsigned int ms_depth_rb_ = 0;
  unsigned int resolve_fbo_ = 0;
  unsigned int color_tex_ = 0;

  // Edge shader (VS + GS + FS, supports dashing)
  unsigned int edge_shader_ = 0;

  // Face shader (VS + FS, flat shading with dFdx/dFdy)
  unsigned int face_shader_ = 0;

  // Geometry buffers
  unsigned int vao_ = 0;
  unsigned int vbo_ = 0;
  unsigned int front_ebo_ = 0;
  unsigned int back_ebo_ = 0;
  unsigned int tri_ebo_ = 0;

  // CPU mesh data for per-frame edge classification
  std::vector<float> vertices_;           // 3 floats per vertex (for perspective-correct edge classification)
  std::vector<int> all_edges_;            // edge vertex pairs
  std::vector<float> edge_face_normals_;  // 6 floats per edge
  int vertex_count_ = 0;
  int total_edge_count_ = 0;
  int tri_count_ = 0;
};

}  // namespace lumice::gui

#endif  // LUMICE_GUI_CRYSTAL_RENDERER_HPP
