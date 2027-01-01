#include "gui/lamp_density_renderer.hpp"

#include <algorithm>
#include <utility>

#include "gui/gl_common.h"
#include "gui/gui_logger.hpp"

namespace lumice::gui {
namespace {
// Preserve caller state, including separate read/draw targets and texture unit 0.
struct GlState {
  GLint draw, read, viewport[4], program, vao, buffer, active, texture, src_rgb, dst_rgb, src_alpha, dst_alpha;
  GLint equation_rgb, equation_alpha, pack_buffer, unpack_buffer;
  GLboolean color_mask[4];
  GLfloat clear[4];
  GLboolean blend, depth, scissor, point_size, srgb;
  GlState() {
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    glGetIntegerv(GL_BLEND_SRC_RGB, &src_rgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &dst_rgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &src_alpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &dst_alpha);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &equation_rgb);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &equation_alpha);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
    glGetBooleanv(GL_COLOR_WRITEMASK, color_mask);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack_buffer);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack_buffer);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    blend = glIsEnabled(GL_BLEND);
    depth = glIsEnabled(GL_DEPTH_TEST);
    scissor = glIsEnabled(GL_SCISSOR_TEST);
    point_size = glIsEnabled(GL_PROGRAM_POINT_SIZE);
    srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
  }
  ~GlState() {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glUseProgram(program);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBindTexture(GL_TEXTURE_2D, texture);
    glActiveTexture(active);
    glBlendFuncSeparate(src_rgb, dst_rgb, src_alpha, dst_alpha);
    glBlendEquationSeparate(equation_rgb, equation_alpha);
    glClearColor(clear[0], clear[1], clear[2], clear[3]);
    glColorMask(color_mask[0], color_mask[1], color_mask[2], color_mask[3]);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, pack_buffer);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, unpack_buffer);
    const auto restore = [](GLenum flag, GLboolean value) { value ? glEnable(flag) : glDisable(flag); };
    restore(GL_BLEND, blend);
    restore(GL_DEPTH_TEST, depth);
    restore(GL_SCISSOR_TEST, scissor);
    restore(GL_PROGRAM_POINT_SIZE, point_size);
    restore(GL_FRAMEBUFFER_SRGB, srgb);
  }
};
unsigned Program(const char* vertex, const char* fragment) {
  unsigned program = glCreateProgram();
  for (const auto& stage :
       { std::pair<GLenum, const char*>{ GL_VERTEX_SHADER, vertex }, { GL_FRAGMENT_SHADER, fragment } }) {
    const auto shader = glCreateShader(stage.first);
    glShaderSource(shader, 1, &stage.second, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char log[2048]{};
      glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
      GUI_LOG_ERROR("Lamp Density shader: {}", log);
      glDeleteShader(shader);
      glDeleteProgram(program);
      return 0;
    }
    glAttachShader(program, shader);
    glDeleteShader(shader);
  }
  glLinkProgram(program);
  GLint ok = 0;
  glGetProgramiv(program, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[2048]{};
    glGetProgramInfoLog(program, sizeof(log), nullptr, log);
    GUI_LOG_ERROR("Lamp Density program: {}", log);
    glDeleteProgram(program);
    return 0;
  }
  return program;
}
// clang-format off
constexpr const char* kPointVertex = R"glsl(#version 330 core
layout(location=0) in vec4 point;
uniform float diameter;
uniform vec2 viewport;
out vec2 radial;
out vec2 mass;
void main() {
  radial = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
  // Expand before clipping so a sprite whose center is outside still contributes.
  gl_Position = vec4(point.xy + radial * diameter / viewport, 0, 1);
  mass = vec2(point.z, point.z * point.w);
}
)glsl";
constexpr const char* kPointFragment = R"glsl(#version 330 core
in vec2 mass;
in vec2 radial;
uniform float diameter;
out vec2 density;
void main() {
  float r2 = dot(radial, radial);
  // Compact radial kernel, normalized by area so sprite size does not multiply Y.
  float kernel = r2 < 1.0 ? 12.0 * pow(1.0-r2, 2.0) / (3.14159265359 * diameter * diameter) : 0.0;
  density = mass * kernel;
}
)glsl";
constexpr const char* kToneVertex = R"glsl(#version 330 core
out vec2 uv;
void main() {
  vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
  uv = p;
  gl_Position = vec4(p * 2.0 - 1.0, 0, 1);
}
)glsl";
constexpr const char* kToneFragment = R"glsl(#version 330 core
in vec2 uv;
uniform sampler2D accumulation;
uniform float reference;
uniform float outside;
out vec4 color;
void main() {
  vec2 density = texture(accumulation, uv).rg;
  float y = density.g + outside * max(0.0, density.r-density.g);
  float level = reference > 0.0 ? clamp(log(1.0+100.0*y/reference)/log(101.0),0.0,1.0) : 0.0;
  vec3 plum=vec3(0.09,0.025,0.12), crimson=vec3(0.55,0.08,0.22);
  vec3 amber=vec3(0.95,0.40,0.08), gold=vec3(1.0,0.91,0.55);
  vec3 ink = level < 0.333333 ? mix(plum,crimson,level*3.0) :
             level < 0.666667 ? mix(crimson,amber,level*3.0-1.0) : mix(amber,gold,level*3.0-2.0);
  color=vec4(mix(vec3(0.025,0.03,0.04),ink,level),1);
}
)glsl";
// clang-format on
}  // namespace
bool LampDensityRenderer::Initialize() {
  if (point_program_) {
    return true;
  }
  point_program_ = Program(kPointVertex, kPointFragment);
  tone_program_ = Program(kToneVertex, kToneFragment);
  if (!point_program_ || !tone_program_) {
    Destroy();
    return false;
  }
  glGenVertexArrays(1, &vao_);
  glGenBuffers(1, &vbo_);
  glBindVertexArray(vao_);
  glBindBuffer(GL_ARRAY_BUFFER, vbo_);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(LampDensityVertex), nullptr);
  glVertexAttribDivisor(0, 1);
  glGenFramebuffers(1, &accumulation_fbo_);
  glGenFramebuffers(1, &color_fbo_);
  glGenTextures(1, &accumulation_);
  glGenTextures(1, &color_);
  return true;
}
bool LampDensityRenderer::Resize(int width, int height) {
  for (int pass = 0; pass < 2; ++pass) {
    glBindTexture(GL_TEXTURE_2D, pass == 0 ? accumulation_ : color_);
    glTexImage2D(GL_TEXTURE_2D, 0, pass == 0 ? GL_RG32F : GL_RGBA8, width, height, 0, pass == 0 ? GL_RG : GL_RGBA,
                 GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, pass == 0 ? accumulation_fbo_ : color_fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pass == 0 ? accumulation_ : color_, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
      GUI_LOG_ERROR("Lamp Density framebuffer unavailable");
      return false;
    }
  }
  width_ = width;
  height_ = height;
  return true;
}
bool LampDensityRenderer::Render(int width, int height, const std::vector<LampDensityVertex>& points, float diameter,
                                 bool selected_only, bool auto_scale) {
  if (width <= 0 || height <= 0 || diameter < 1) {
    return false;
  }
  if (valid_ && width == width_ && height == height_ && diameter == diameter_ && selected_only == selected_only_ &&
      auto_scale == auto_scale_ && points == points_) {
    return true;
  }
  const GlState saved;
  valid_ = false;
  if (!Initialize() || ((width != width_ || height != height_) && !Resize(width, height))) {
    return false;
  }
  glViewport(0, 0, width, height);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_FRAMEBUFFER_SRGB);
  glEnable(GL_PROGRAM_POINT_SIZE);
  glBindFramebuffer(GL_FRAMEBUFFER, accumulation_fbo_);
  glClearColor(0, 0, 0, 0);
  glClear(GL_COLOR_BUFFER_BIT);
  glEnable(GL_BLEND);
  glBlendEquation(GL_FUNC_ADD);
  glBlendFunc(GL_ONE, GL_ONE);
  glUseProgram(point_program_);
  glUniform1f(glGetUniformLocation(point_program_, "diameter"), diameter);
  glUniform2f(glGetUniformLocation(point_program_, "viewport"), static_cast<float>(width), static_cast<float>(height));
  glBindVertexArray(vao_);
  glBindBuffer(GL_ARRAY_BUFFER, vbo_);
  glBufferData(GL_ARRAY_BUFFER, points.size() * sizeof(LampDensityVertex), points.data(), GL_DYNAMIC_DRAW);
  glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(points.size()));
  // Recomputed only on data/view/selection changes; no temporal exposure adaptation.
  std::vector<float> pixels(static_cast<std::size_t>(width) * height * 2);
  glReadPixels(0, 0, width, height, GL_RG, GL_FLOAT, pixels.data());
  float reference = 0;
  for (std::size_t i = auto_scale ? 1 : 0; i < pixels.size(); i += 2) {
    reference = std::max(reference, pixels[i]);
  }
  glBindFramebuffer(GL_FRAMEBUFFER, color_fbo_);
  glDisable(GL_BLEND);
  glUseProgram(tone_program_);
  glBindTexture(GL_TEXTURE_2D, accumulation_);
  glUniform1i(glGetUniformLocation(tone_program_, "accumulation"), 0);
  glUniform1f(glGetUniformLocation(tone_program_, "reference"), reference);
  glUniform1f(glGetUniformLocation(tone_program_, "outside"), selected_only ? 0 : 0.06f);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  points_ = points;
  diameter_ = diameter;
  selected_only_ = selected_only;
  auto_scale_ = auto_scale;
  valid_ = true;
  return true;
}
void LampDensityRenderer::Destroy() {
  glDeleteTextures(1, &accumulation_);
  glDeleteTextures(1, &color_);
  glDeleteFramebuffers(1, &accumulation_fbo_);
  glDeleteFramebuffers(1, &color_fbo_);
  glDeleteBuffers(1, &vbo_);
  glDeleteVertexArrays(1, &vao_);
  glDeleteProgram(point_program_);
  glDeleteProgram(tone_program_);
  accumulation_ = color_ = accumulation_fbo_ = color_fbo_ = vbo_ = vao_ = point_program_ = tone_program_ = 0;
  width_ = height_ = 0;
  points_.clear();
  valid_ = false;
}
}  // namespace lumice::gui
