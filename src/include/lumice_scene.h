#ifndef LUMICE_SCENE_H_
#define LUMICE_SCENE_H_
#include "lumice_base.h"
#ifdef __cplusplus
extern "C" {
#endif
// Editor/export resource limits; Core JSON semantics are defined by the Core parser.
#define LUMICE_MAX_CONFIG_CRYSTALS 256
#define LUMICE_MAX_CONFIG_FILTERS 256
#define LUMICE_MAX_CONFIG_RENDERERS 4
#define LUMICE_MAX_CONFIG_SCATTER_LAYERS 8
#define LUMICE_MAX_CONFIG_SCATTER_ENTRIES 256
#define LUMICE_MAX_CONFIG_RAYPATH_LEN 64
#define LUMICE_MAX_CONFIG_SPECTRUM_ENTRIES 255
#define LUMICE_MAX_CONFIG_COMPLEX 32    // max complex-filter composition records per config
#define LUMICE_MAX_CONFIG_CLAUSES 4096  // sanity ceiling: max OR clauses per complex filter
#define LUMICE_MAX_CONFIG_TERMS 64      // sanity ceiling: max AND terms per clause
#define LUMICE_MAX_CONFIG_COLOR_CLASSES 64
#define LUMICE_MAX_CONFIG_COLOR_REFS 32
#define LUMICE_MAX_CONFIG_GRID_LINES 64
#define LUMICE_MAX_CONFIG_MARKERS 6
#define LUMICE_FILTER_TYPE_UNSET 0
#define LUMICE_FILTER_TYPE_NONE 1
#define LUMICE_FILTER_TYPE_RAYPATH 2
#define LUMICE_FILTER_TYPE_ENTRY_EXIT 3
#define LUMICE_FILTER_TYPE_DIRECTION 4
#define LUMICE_FILTER_TYPE_CRYSTAL 5
#define LUMICE_FILTER_TYPE_COMPLEX 6
#define LUMICE_DEFAULT_SUN_DIAMETER_DEG 0.0f
#define LUMICE_COLOR_COMBINE_ANY 0
#define LUMICE_COLOR_COMBINE_ALL 1
#define LUMICE_COLOR_MODE_DOMINANT 0
#define LUMICE_COLOR_MODE_ADDITIVE 1
#define LUMICE_COLOR_MODE_PAINTER 2
#define LUMICE_RAY_ALLOCATION_PROPORTIONAL 0
#define LUMICE_RAY_ALLOCATION_ADAPTIVE 1
#define LUMICE_EV_MODE_RELATIVE 0
#define LUMICE_EV_MODE_ABSOLUTE 1
#define LUMICE_TONE_SCREEN 0
#define LUMICE_TONE_PRINT 1
#define LUMICE_RAY_COLOR_NATURAL (-1.0f)
#define LUMICE_RAY_COLOR_IS_NATURAL(rgb) ((rgb)[0] < 0.0f)
#define LUMICE_DISPLAY_MODE_NORMAL 0
#define LUMICE_DISPLAY_MODE_CHANNEL_BR 1
#define LUMICE_VISIBLE_UPPER 0
#define LUMICE_VISIBLE_LOWER 1
#define LUMICE_VISIBLE_FULL 2

typedef enum LUMICE_LightSourceType_ { LUMICE_LIGHT_SUN = 0, LUMICE_LIGHT_LAMP = 1 } LUMICE_LightSourceType;
LUMICE_API size_t LUMICE_GetActiveScatteringLayerCount(LUMICE_LightSourceType type, size_t configured_count);

// Caller-owned diagnostics. Cleared on success; code mirrors the function result.
// byte_offset is 1-based for syntax errors, 0 otherwise. message retains Core's field context.
typedef struct LUMICE_SceneDiagnostic_ {
  LUMICE_ErrorCode code;
  size_t byte_offset;
  char message[2048];
} LUMICE_SceneDiagnostic;

// Immutable validated Core JSON configuration. On failure *out_scene is NULL.
// All text is UTF-8, consumed during the call. No exceptions cross this boundary.
LUMICE_API LUMICE_ErrorCode LUMICE_SceneFromJson(const char* json_str, LUMICE_Scene** out_scene);
LUMICE_API LUMICE_ErrorCode LUMICE_SceneFromJsonFile(const char* filename, LUMICE_Scene** out_scene);
LUMICE_API LUMICE_ErrorCode LUMICE_SceneFromJsonWithDiagnostic(const char* json_str, LUMICE_Scene** out_scene,
                                                               LUMICE_SceneDiagnostic* diagnostic);
LUMICE_API LUMICE_ErrorCode LUMICE_SceneFromJsonFileWithDiagnostic(const char* filename, LUMICE_Scene** out_scene,
                                                                   LUMICE_SceneDiagnostic* diagnostic);
LUMICE_API LUMICE_Scene* LUMICE_SceneClone(const LUMICE_Scene* scene);
LUMICE_API void LUMICE_SceneDestroy(LUMICE_Scene* scene);
// RFC 7396 merge patch, applied to canonical JSON then validated by Core. Source is unchanged.
LUMICE_API LUMICE_ErrorCode LUMICE_SceneMergePatch(const LUMICE_Scene* scene, const char* patch,
                                                   LUMICE_Scene** out_scene, LUMICE_SceneDiagnostic* diagnostic);
// Engine-normalized JSON: defaults and legacy conversions come from Core's codec.
// out_len excludes NUL. Size query: NULL buffer, size 0. Short buffers truncate and NUL-terminate.
LUMICE_API LUMICE_ErrorCode LUMICE_SceneToJson(const LUMICE_Scene* scene, char* out_buf, size_t buf_size,
                                               size_t* out_len);
// Narrow read-only renderer metadata. Index preserves authored render-array order.
typedef struct LUMICE_SceneRendererInfo_ {
  int id;
  int resolution_w, resolution_h;
  int lens_type;
  float lens_fov;
  int lens_shift[2];
  float overlap;
  float view_azimuth, view_elevation, view_roll;
  int visible, front, ev_mode;
} LUMICE_SceneRendererInfo;
LUMICE_API int LUMICE_SceneRendererCount(const LUMICE_Scene* scene);
LUMICE_API LUMICE_ErrorCode LUMICE_SceneGetRenderer(const LUMICE_Scene* scene, int index,
                                                    LUMICE_SceneRendererInfo* out);
#ifdef __cplusplus
}
#endif
#endif
