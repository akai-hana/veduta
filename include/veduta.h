/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Veduta - nonlinear camera projections for C99 and GLSL 330.
 *
 * Conventions: NDC is OpenGL style (x right, y up); camera-local/view space
 * has z backward (forward is -z). Angles are degrees; horizontal FOV describes
 * display width, and aspect scales the NDC y extent.
 *
 * Public functions are stateless, allocate no memory, use no mutable globals,
 * and are safe for concurrent calls with distinct outputs. Projectors are
 * plain values that may be copied.
 *
 * Constructors sanitize inputs (see vd_projector_init/create/auto/reconfigure).
 * Fields of vd_projector are read-only by contract: API callers must not edit
 * them by hand.
 *
 * Mapping entry points without a _checked suffix are the trusted fast path:
 * they assume a projector produced by a constructor (or already validated) and
 * omit structural revalidation. The _checked variants validate the projector
 * like vd_projector_validate before mapping and are intended for projectors
 * deserialized, loaded from disk/network, or otherwise potentially corrupted.
 * Both paths still reject invalid inputs and mathematical domain failures with
 * VD_INVALID; all paths are memory-safe for arbitrary projector bytes.
 */

#ifndef VEDUTA_H
#define VEDUTA_H

#include "veduta_defs.inc"

#ifdef __cplusplus
extern "C" {
#endif

#define VD_VERSION_MAJOR 3
#define VD_VERSION_MINOR 0
#define VD_VERSION_PATCH 1

/* Explicit symbol visibility for shared builds. */
#ifndef VD_API
#  if defined(_WIN32) || defined(__CYGWIN__)
#    if defined(VD_EXPORTS)
#      define VD_API __declspec(dllexport)
#    elif defined(VD_SHARED)
#      define VD_API __declspec(dllimport)
#    else
#      define VD_API
#    endif
#  elif defined(__GNUC__) && (defined(VD_SHARED) || defined(VD_EXPORTS))
#    define VD_API __attribute__((visibility("default")))
#  else
#    define VD_API
#  endif
#endif

typedef enum vd_projection {
    VD_RECTILINEAR = VD_PROJ_RECTILINEAR,
    VD_PANINI = VD_PROJ_PANINI,
    VD_STEREOGRAPHIC = VD_PROJ_STEREOGRAPHIC,
    VD_MERCATOR = VD_PROJ_MERCATOR,
    VD_EQUIRECTANGULAR = VD_PROJ_EQUIRECTANGULAR,
    VD_PROJECTION_COUNT = VD_PROJ_COUNT
} vd_projection;

typedef enum vd_lens_mode {
    VD_LENS_OFF = 0,    /* plain rectilinear */
    VD_LENS_AUTO = 1,   /* rectilinear -> Panini -> Mercator */
    VD_LENS_MANUAL = 2  /* blend projection_a into projection_b */
} vd_lens_mode;

typedef enum vd_status {
    VD_OK = 0,
    VD_BEHIND = 1,  /* direction/point has non-positive view depth */
    VD_INVALID = 2  /* bad input/projector, undefined domain, seam, or singularity */
} vd_status;

/* Direct-raster support classification returned by vd_projector_direct_support. */
typedef enum vd_direct_support {
    VD_DIRECT_NONE = 0,       /* sampled direct mapping is not safe */
    VD_DIRECT_CONSTRAINED = 1,/* finite/tessellated mapping only; grid safe */
    VD_DIRECT_FULL = 2        /* untessellated rectilinear direct raster is safe */
} vd_direct_support;

/* Projection metadata with static lifetime. Never returns NULL; invalid
 * projection IDs return the rectilinear entry. */
typedef struct vd_projection_info {
    const char *name;
    float max_hfov_deg;
    float curvature;
    unsigned flags; /* VD_INFO_* bits */
} vd_projection_info;

VD_API const vd_projection_info *vd_projection_info_get(vd_projection projection);

/* Projection-aware FOV conversion. Inputs sanitize to hfov [1, 360], vfov
 * [0.001, 360], aspect [0.001, 1000], with NaN -> 90; invalid projection IDs
 * use rectilinear. hfov clamps to the projection maximum. Outputs are finite
 * and positive. vfov_to_hfov saturates to the projection maximum at the exact
 * limits documented in veduta(3); all other results clamp to
 * [1, projection maximum]. */
VD_API float vd_projection_hfov_to_vfov(
    vd_projection projection,
    float hfov_deg,
    float aspect);
VD_API float vd_projection_vfov_to_hfov(
    vd_projection projection,
    float vfov_deg,
    float aspect);

/* Radians of projection space per NDC unit before aspect. Sanitizes hfov and
 * caps it at the projection maximum; invalid projection IDs use rectilinear. */
VD_API float vd_projection_scale(vd_projection projection, float hfov_deg);

/*
 * Compatibility: rectilinear pinhole FOV helpers, not projection-aware.
 * Prefer vd_projection_hfov_to_vfov / vd_projection_vfov_to_hfov. Angles are
 * sanitized like hfov and clamped to [1, 178] degrees; aspect is sanitized;
 * NaN angles become 90.
 */
VD_API float vd_hfov_to_vfov(float hfov_deg, float aspect);
VD_API float vd_vfov_to_hfov(float vfov_deg, float aspect);

/* Lens settings resolved by vd_projector_init/reconfigure. */
typedef struct vd_lens_config {
    vd_lens_mode mode;
    float fov_deg; /* display horizontal FOV */
    vd_projection projection_a;
    vd_projection projection_b;
    float blend; /* 0 = A, 1 = B */
} vd_lens_config;

/*
 * Resolved projector value. Read-only by contract; construct with
 * vd_projector_init/create/auto and modify with vd_projector_reconfigure.
 *
 * scale_a and scale_b are the active projection scales computed from hfov_deg
 * and capped at each projection's maximum. A projector is valid iff both
 * projection IDs are valid and projection_a <= projection_b, blend is finite
 * in [0, 1], hfov_deg is finite in [1, 360], aspect is finite in [0.001, 1000],
 * and both active scales are finite and match their recomputed values within
 * the documented validation tolerance. Interior blends are canonical:
 * constructors order the pair by projection ID and invert blend when swapping,
 * so mapping is symmetric (A,B,t) == (B,A,1-t).
 * direct_support is the cached direct-raster classification computed once by
 * the constructor; queries never resample the display grid.
 */
typedef struct vd_projector {
    vd_projection projection_a;
    vd_projection projection_b;
    float blend;
    float hfov_deg;
    float aspect;
    float scale_a;
    float scale_b;
    vd_direct_support direct_support;
} vd_projector;

/* Primary constructor: resolve lens settings. NULL lens means auto at 90
 * degrees; invalid mode falls back to OFF. Invalid fields are sanitized:
 * NaN hfov -> 90 and clamp [1, 360]; NaN aspect -> VD_MIN_ASPECT and clamp
 * [VD_MIN_ASPECT, VD_MAX_ASPECT]; NaN blend -> 0 and clamp [0, 1]; invalid
 * projection -> rectilinear. Always returns a valid projector. */
VD_API vd_projector vd_projector_init(const vd_lens_config *lens, float aspect);

/* Convenience constructor for a manual projector; sanitizes like init. */
VD_API vd_projector vd_projector_create(
    vd_projection projection_a,
    vd_projection projection_b,
    float blend,
    float hfov_deg,
    float aspect);

/* Convenience constructor for the auto lens curve; sanitizes like init. */
VD_API vd_projector vd_projector_auto(float hfov_deg, float aspect);

/* Validate public fields and derived scales. Returns VD_OK or VD_INVALID only
 * (NULL, bad enum/ranges, descending canonical pair, or inconsistent scales). */
VD_API vd_status vd_projector_validate(const vd_projector *projector);

/* Atomically replace *projector with the sanitized result of resolving lens at
 * aspect. Returns VD_INVALID (leaving *projector unchanged) only when
 * projector is NULL; all lens/aspect inputs sanitize like vd_projector_init. */
VD_API vd_status vd_projector_reconfigure(
    vd_projector *projector,
    const vd_lens_config *lens,
    float aspect);

/* Exact minimal shader snapshot derived from a valid projector. Contains only
 * the active projection scales; no hfov or all-projection scale table. */
typedef struct vd_projection_uniforms {
    float aspect;
    float scale_a;
    float scale_b;
    int projection_a;
    int projection_b;
    float blend;
} vd_projection_uniforms;

/* Copies the exact shader snapshot from a valid projector. Returns 1 on
 * success; returns 0 and zeroes *out on NULL or invalid projector/out. */
VD_API int vd_projector_uniforms(
    const vd_projector *projector,
    vd_projection_uniforms *out);

/* Blend-weighted curvature hint; returns 0 for NULL or invalid projectors. */
VD_API float vd_projector_curvature(const vd_projector *projector);

/* Display NDC -> unit camera-local ray (forward -z), trusted fast path.
 * Returns VD_OK or VD_INVALID (NULL/domain/math failure). Zeroes out on
 * failure; out may not alias inputs. */
VD_API vd_status vd_screen_to_ray(
    const vd_projector *projector,
    float ndc_x,
    float ndc_y,
    float out_xyz[3]);

/* Checked variant of vd_screen_to_ray; validates projector structurally first. */
VD_API vd_status vd_screen_to_ray_checked(
    const vd_projector *projector,
    float ndc_x,
    float ndc_y,
    float out_xyz[3]);

/* Camera-local direction -> display NDC; magnitude is ignored. Trusted fast
 * path. Pure rectilinear directions at/behind the camera return VD_BEHIND;
 * full-sphere projections may map behind directions finitely. Invalid input,
 * nonlinear singularities/seams, and failed blends return VD_INVALID. On any
 * non-OK status both outputs are zeroed; outputs may not alias inputs. */
VD_API vd_status vd_project_direction(
    const vd_projector *projector,
    float x,
    float y,
    float z,
    float *out_ndc_x,
    float *out_ndc_y);

/* Checked variant of vd_project_direction; validates projector first. */
VD_API vd_status vd_project_direction_checked(
    const vd_projector *projector,
    float x,
    float y,
    float z,
    float *out_ndc_x,
    float *out_ndc_y);

/* Camera-local view position -> OpenGL clip space; trusted fast path.
 * Requires finite near > 0 and far > near (else VD_INVALID). Prominent depth
 * rule: -view_z <= 0 returns VD_BEHIND even for full-sphere projections that
 * can map the direction finitely. Depth is standard OpenGL clip-space depth.
 * On any non-OK status all four outputs are zeroed; outputs may not alias
 * inputs or each other. */
VD_API vd_status vd_project_clip(
    const vd_projector *projector,
    float view_x,
    float view_y,
    float view_z,
    float near_plane,
    float far_plane,
    float out_clip_xyzw[4]);

/* Checked variant of vd_project_clip; validates projector first. */
VD_API vd_status vd_project_clip_checked(
    const vd_projector *projector,
    float view_x,
    float view_y,
    float view_z,
    float near_plane,
    float far_plane,
    float out_clip_xyzw[4]);

/* Classify direct-raster support from the constructor-cached fixed 9x9 NDC
 * grid heuristic. NONE: sampled mapping fails; CONSTRAINED: grid maps finitely
 * and round-trips within tolerance (tessellate nonlinear lenses); FULL: also
 * curvature == 0 (rectilinear) so untessellated direct clipping is safe.
 * NULL/invalid projectors return VD_DIRECT_NONE. */
VD_API vd_direct_support vd_projector_direct_support(
    const vd_projector *projector);

/* Compatibility wrappers: supported == (direct_support == VD_DIRECT_FULL);
 * mapping_supported == (direct_support != VD_DIRECT_NONE). */
VD_API int vd_projector_direct_supported(const vd_projector *projector);
VD_API int vd_projector_direct_mapping_supported(const vd_projector *projector);

/*
 * GLSL 330 snippets (state passed explicitly, no uniforms):
 *
 * vd_glsl_ray() defines:
 *   struct vdProjectorUniforms {
 *       float aspect; float scale_a; float scale_b;
 *       int projection_a; int projection_b; float blend;
 *   };
 *   bool vd_screen_to_ray_checked(vec2 ndc, vdProjectorUniforms u, out vec3 ray);
 *   vec3 vd_screen_to_ray(vec2 ndc, vdProjectorUniforms u);
 *
 * vd_glsl_direct() (requires vd_glsl_ray() first) defines:
 *   bool vd_forward_ndc_checked(vec3 dir, vdProjectorUniforms u, out vec2 ndc);
 *   vec2 vd_forward_ndc(vec3 dir, vdProjectorUniforms u);
 *   bool vd_direct_clip_checked(vec3 view_pos, vdProjectorUniforms u,
 *                               float near_plane, float far_plane, out vec4 clip);
 *   vec4 vd_direct_clip(vec3 view_pos, vdProjectorUniforms u,
 *                       float near_plane, float far_plane);
 *
 * u is built from vd_projection_uniforms (aspect, scale_a/b, projection_a/b,
 * blend). The plain functions are trusted fast paths: they skip
 * uniform-structure validation and only reject bad inputs/domains. The
 * *_checked variants validate aspect, active scales, projections, blend, and
 * near/far with the same bounds as C before mapping.
 * Failure sentinels are vec3(0)/vec2(0)/vec4(0). vec3(0) is never a valid unit
 * ray; vec2(0) is both a valid optical-axis result and the failure sentinel;
 * use the *_checked variants when the axis/failure distinction or untrusted
 * snapshot protection matters, or test all(equal(clip, vec4(0))) / clip.w <= 0
 * and discard/degenerate.
 * Snippets contain no uniform declarations. They return NULL when Veduta is
 * built without GLSL (VEDUTA_ENABLE_GLSL=OFF).
 */
VD_API const char *vd_glsl_ray(void);
VD_API const char *vd_glsl_direct(void);

#ifdef __cplusplus
}
#endif

#endif /* VEDUTA_H */
