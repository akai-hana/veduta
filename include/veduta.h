/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Veduta - nonlinear-projection rendering
 *
 * A small, dependency-free C library providing projection math and GLSL
 * snippets for direct rasterization and inverse ray mapping of rectilinear,
 * Panini, stereographic, Mercator, and equirectangular lenses.
 *
 * Conventions:
 *   - NDC is OpenGL style: x right in [-1, 1], y up in [-1, 1].
 *   - Camera-local space is OpenGL view space: x right, y up, z backward
 *     (the camera looks down -z).
 *   - Field-of-view angles are in degrees; horizontal FOV is the display
 *     width. Internal projection scales are in radians.
 *   - The y extent of NDC corresponds to the display aspect ratio stored in
 *     the projector, so the same horizontal FOV maps consistently at any
 *     window shape.
 *
 * Input sanitization (constructors never return an invalid projector):
 *   - Non-finite horizontal FOV is replaced by 90 degrees; finite values are
 *     clamped to [VD_MIN_HFOV_DEG, VD_MAX_HFOV_DEG].
 *   - Non-finite aspect is replaced by VD_MIN_ASPECT; finite values are
 *     clamped to [VD_MIN_ASPECT, VD_MAX_ASPECT].
 *   - NaN blend is replaced by 0; infinities clamp to 0 or 1.
 *   - Invalid projection enums fall back to rectilinear.
 *   - Invalid lens modes fall back to VD_LENS_OFF.
 * Mapping functions validate the projector again, so a manually mutated
 * projector with non-finite/out-of-range fields or tiny/non-finite scales is
 * rejected with VD_INVALID rather than producing NaN.
 */

#ifndef VEDUTA_H
#define VEDUTA_H

#ifdef __cplusplus
extern "C" {
#endif

#define VD_VERSION_MAJOR 0
#define VD_VERSION_MINOR 1
#define VD_VERSION_PATCH 0

/* Input sanitization bounds. The GLSL snippets enforce the same aspect,
 * scale, projection, blend, and finite-input ranges as the C mapping API;
 * the vertical FOV bounds apply to the projection-aware FOV conversions. */
#define VD_MIN_HFOV_DEG 1.0f
#define VD_MAX_HFOV_DEG 360.0f
#define VD_MIN_VFOV_DEG 0.001f
#define VD_MAX_VFOV_DEG 360.0f
#define VD_MIN_ASPECT 0.001f
#define VD_MAX_ASPECT 1000.0f

typedef enum vd_projection {
    VD_RECTILINEAR = 0,
    VD_PANINI = 1,
    VD_STEREOGRAPHIC = 2,
    VD_MERCATOR = 3,
    VD_EQUIRECTANGULAR = 4,
    VD_PROJECTION_COUNT = 5
} vd_projection;

typedef enum vd_lens_mode {
    VD_LENS_OFF = 0,    /* plain rectilinear */
    VD_LENS_AUTO = 1,   /* Flex FOV curve: rectilinear -> Panini -> Mercator */
    VD_LENS_MANUAL = 2  /* blend projection_a into projection_b */
} vd_lens_mode;

typedef enum vd_status {
    VD_OK = 0,
    VD_BEHIND = 1,  /* point/direction is behind the camera for this map */
    VD_INVALID = 2  /* undefined: bad input, seam, singularity, out of domain */
} vd_status;

/* Projection domain hints (bit flags in vd_projection_info.flags). */
#define VD_INFO_SEAM 1u      /* has a horizontal wrap seam */
#define VD_INFO_ANTIPODE 2u  /* singular opposite the view axis */
#define VD_INFO_POLES 4u     /* vertical poles reach infinity or pinch */

/* Auto lens curve breakpoints, in degrees of horizontal FOV. The blend weight
 * uses smoothstep on each segment, so value and slope are continuous at 90,
 * 160, and 300 degrees. Boundary ownership: < 90 rectilinear, [90,160)
 * rectilinear->Panini, [160,300) Panini->Mercator, >= 300 Mercator. */
#define VD_AUTO_RECTILINEAR_MAX_HFOV 90.0f
#define VD_AUTO_PANINI_MAX_HFOV 160.0f
#define VD_AUTO_MERCATOR_MAX_HFOV 300.0f

/* Direct-raster support heuristic constants (see direct_supported). */
#define VD_DIRECT_GRID_STEPS 8
#define VD_DIRECT_MIN_FORWARD_Z 0.05f
#define VD_DIRECT_ROUNDTRIP_TOL 2e-3f

/* Projection metadata. `curvature` is a tessellation hint: relative
 * curvature of a flat surface under the lens, 0 for rectilinear; higher
 * values want denser subdivision near the camera. It is not a required
 * mesh resolution. The returned pointer has static lifetime. Invalid enum
 * values return the rectilinear entry. */
typedef struct vd_projection_info {
    const char *name;
    float max_hfov_deg; /* supported horizontal FOV ceiling, in degrees */
    float curvature;    /* tessellation hint; 0 for rectilinear */
    unsigned flags;     /* VD_INFO_* bits */
} vd_projection_info;

/* Projection metadata with static lifetime. Never returns NULL; invalid enum
 * values fall back to VD_RECTILINEAR. */
const vd_projection_info *vd_projection_info_get(vd_projection projection);

/* Rectilinear perspective FOV conversions between horizontal and vertical
 * angles. These are not a general nonlinear-projection FOV conversion: they
 * assume a pinhole/rectilinear frustum. Inputs are sanitized as described
 * above, inputs and outputs are clamped to [1, 178] degrees, and the aspect
 * is sanitized to [VD_MIN_ASPECT, VD_MAX_ASPECT]. Non-finite angles are
 * replaced by 90 degrees. */
float vd_hfov_to_vfov(float hfov_deg, float aspect);
float vd_vfov_to_hfov(float vfov_deg, float aspect);

/* Projection-aware FOV conversions for a display aspect. Unlike the
 * rectilinear helpers above, these account for each projection's mapping
 * over the full supported FOV range:
 *   - rectilinear and Panini: vfov = 2 atan(scale / aspect);
 *   - stereographic:          vfov = 4 atan(scale / aspect);
 *   - Mercator:               vfov = 4 atan(tanh(scale / (2*aspect)));
 *   - equirectangular:        latitude extent, saturating at 180 degrees
 *                             when the display reaches past the poles.
 * Invalid projections fall back to rectilinear. Horizontal/vertical FOV
 * inputs are sanitized as described above (NaN becomes 90 degrees, finite
 * values clamped to [VD_MIN_HFOV_DEG, VD_MAX_HFOV_DEG] or
 * [VD_MIN_VFOV_DEG, VD_MAX_VFOV_DEG]) and aspect is sanitized to
 * [VD_MIN_ASPECT, VD_MAX_ASPECT]. The horizontal FOV is clamped to the
 * projection's supported maximum; outputs are always finite and positive.
 *
 * vfov_to_hfov saturates unreachable vertical angles to the projection's
 * maximum supported horizontal FOV: >= 180 degrees for rectilinear, Panini,
 * and Mercator, >= 360 degrees for stereographic, and > 180 degrees for
 * equirectangular. Other results are clamped to
 * [VD_MIN_HFOV_DEG, projection max]. */
float vd_projection_hfov_to_vfov(
    vd_projection projection,
    float hfov_deg,
    float aspect);
float vd_projection_vfov_to_hfov(
    vd_projection projection,
    float vfov_deg,
    float aspect);

/* Screen-to-ray scale in radians of projection space per NDC unit (before
 * aspect), clamped to the projection's supported horizontal FOV and to
 * [VD_MIN_HFOV_DEG, VD_MAX_HFOV_DEG]. Invalid projections fall back to
 * rectilinear; non-finite FOV is replaced by 90 degrees. */
float vd_projection_scale(vd_projection projection, float hfov_deg);

/* Lens settings used to resolve a projector. */
typedef struct vd_lens_config {
    vd_lens_mode mode;
    float fov_deg; /* display horizontal FOV */
    vd_projection projection_a;
    vd_projection projection_b;
    float blend; /* 0 = A, 1 = B */
} vd_lens_config;

/* Resolved mapping for one frame. Cheap to copy and reuse on the CPU or
 * upload to the GLSL snippets. scale[0..3] are the rectilinear, Panini,
 * stereographic, and linear (Mercator/equirectangular) scales. Fields are
 * always finite and sanitized when produced by the constructors below; if
 * mutating a projector manually, keep projections valid, blend in [0, 1],
 * hfov/aspect in their bounds, and every scale finite and >= 1e-6. */
typedef struct vd_projector {
    vd_projection projection_a;
    vd_projection projection_b;
    float blend;
    float hfov_deg;
    float aspect;
    float scale[4];
} vd_projector;

/* Resolve a projector from a lens configuration. A NULL lens resolves the
 * auto curve at 90 degrees horizontal FOV. Invalid lens modes fall back to
 * VD_LENS_OFF. */
vd_projector vd_projector_init(const vd_lens_config *lens, float aspect);

/* Build a projector directly from two projections and a blend weight.
 * Invalid projection values fall back to rectilinear; blend, FOV, and aspect
 * are sanitized as documented at the top of this header. */
vd_projector vd_projector_create(
    vd_projection projection_a,
    vd_projection projection_b,
    float blend,
    float hfov_deg,
    float aspect);

/* Build a projector for the auto lens curve. */
vd_projector vd_projector_auto(float hfov_deg, float aspect);

/* Blend-weighted curvature hint for the resolved projector. Returns 0 for
 * NULL or malformed projectors. */
float vd_projector_curvature(const vd_projector *projector);

/* Inverse mapping: display NDC -> unit camera-local ray (forward is -z).
 * Non-finite NDC, malformed projectors, out-of-domain/singular/overflowing
 * samples return VD_INVALID and write a zero ray. This function only returns
 * VD_OK or VD_INVALID. Output buffers must not alias inputs. */
vd_status vd_screen_to_ray(
    const vd_projector *projector,
    float ndc_x,
    float ndc_y,
    float out_xyz[3]);

/* Forward mapping: camera-local direction (forward is -z) -> display NDC.
 * Direction magnitude is ignored; zero/non-finite directions and malformed
 * projectors return VD_INVALID. Pure rectilinear directions at or behind the
 * camera return VD_BEHIND; pure nonlinear singularities (for example the
 * Panini/stereographic antipode or Mercator poles) return VD_INVALID; a
 * failed blended solve returns VD_INVALID. On any non-OK status both outputs
 * are zeroed. Output buffers must not alias inputs. */
vd_status vd_project_direction(
    const vd_projector *projector,
    float x,
    float y,
    float z,
    float *out_ndc_x,
    float *out_ndc_y);

/* Forward mapping to OpenGL clip space for a camera-local view-space point.
 * near_plane must be finite and > 0, far_plane finite and > near_plane;
 * otherwise the result is VD_INVALID. Points with -view_z <= 0 return
 * VD_BEHIND. Output is standard OpenGL clip space (NDC z in [-1, 1]) where
 * frustum depth is interpolated linearly in clip space. For nonlinear
 * projections the x/y mapping is not projective across a triangle, so
 * tessellate geometry finely; the clip-space depth mapping remains standard.
 * On non-OK, out_clip_xyzw is zeroed. */
vd_status vd_project_clip(
    const vd_projector *projector,
    float view_x,
    float view_y,
    float view_z,
    float near_plane,
    float far_plane,
    float out_clip_xyzw[4]);

/* Returns 1 when the lens is reported safe for a direct native-resolution
 * raster pass without tessellating for projection curvature: the resolved
 * projection is purely rectilinear, every display ray points forward, and
 * the forward mapping round-trips without crossing a seam or singularity.
 * Nonlinear and blended lenses return 0 here because clip-space interpolation
 * across a triangle is only exact for a projective mapping; use
 * vd_projector_direct_mapping_supported with tessellation, or the inverse-ray
 * warp fallback.
 *
 * The check is heuristic: it samples a (VD_DIRECT_GRID_STEPS+1)^2 grid over
 * NDC [-1, 1], requires -ray.z > VD_DIRECT_MIN_FORWARD_Z at every sample, and
 * requires forward/inverse round-trip error <= VD_DIRECT_ROUNDTRIP_TOL.
 * NULL or malformed projectors return 0. */
int vd_projector_direct_supported(const vd_projector *projector);

/* Returns 1 when the forward/display mapping is finite, forward-facing, and
 * round-trips over the same sampled display grid, regardless of projection
 * curvature. This is intended for direct vertex clipping of tessellated
 * nonlinear geometry: it can accept Panini, stereographic, Mercator, and
 * blended lenses where vd_projector_direct_supported returns 0. Callers
 * must still tessellate geometry finely enough for the nonlinear mapping,
 * handle VD_BEHIND/VD_INVALID vertices, and avoid geometry crossing seams or
 * singularities outside the sampled display region. NULL or malformed
 * projectors return 0. */
int vd_projector_direct_mapping_supported(const vd_projector *projector);

/* GLSL 330 snippets. Functions take explicit values so the caller keeps
 * ownership of its uniforms:
 *
 *   vd_glsl_ray():
 *     vec3 vd_screen_to_ray(vec2 ndc, float aspect, vec4 scales,
 *                           ivec2 projections, float blend);
 *
 *   vd_glsl_direct()  (requires vd_glsl_ray() first):
 *     vec2 vd_forward_ndc(vec3 dir, float aspect, vec4 scales,
 *                         ivec2 projections, float blend);
 *     vec4 vd_direct_clip(vec3 view_pos, float aspect, vec4 scales,
 *                         ivec2 projections, float blend,
 *                         float near_plane, float far_plane);
 *
 * `scales` is (rectilinear, panini, stereographic, linear) from
 * vd_projector.scale; `projections` is (A, B) projection indices.
 *
 * GLSL contract:
 *   - Must be concatenated in order: vd_glsl_ray() then vd_glsl_direct().
 *   - The snippets sanitize/validate the same ranges as the C API for the
 *     values passed to them. Inputs must meet the projector contract above;
 *     constructors and C mapping functions also validate hfov_deg, while the
 *     GLSL snippets do not receive that field. Malformed passed values
 *     (non-finite, invalid projection indices, out-of-range aspect/blend,
 *     scales < 1e-6, near <= 0, far <= near, or invalid mapping domains) map
 *     to the sentinels below instead of propagating NaN/Inf.
 *   - `vd_screen_to_ray` returns vec3(0) for invalid input/domain/singularity;
 *     valid results are unit vectors.
 *   - `vd_forward_ndc` returns vec2(0) for invalid/behind/domain failures.
 *     Note that vec2(0) is also the valid projection of the optical axis, so
 *     use the C status API when you need to distinguish the two.
 *   - `vd_direct_clip` returns vec4(0) for invalid/behind/failed cases. Treat
 *     it as a failure sentinel: test for vec4(0) and discard/degenerate the
 *     primitive or substitute an off-frustum position (such as
 *     vec4(2.0, 2.0, 2.0, 1.0)); do not rely on uploading w = 0 as a
 *     portable clipping mechanism.
 *   - Direction magnitude is ignored by `vd_forward_ndc`, so its NDC x/y
 *     outputs are invariant to direction scale. `vd_direct_clip` also
 *     normalizes direction for x/y NDC mapping, but its full clip output
 *     depends on view-space position: clip x/y/w depend on depth and clip z
 *     also depends on depth. Normalize camera-local positions beforehand if
 *     magnitude-independent clip coordinates are required.
 *   - No uniforms or global state are declared; all state is passed in.
 */
const char *vd_glsl_ray(void);
const char *vd_glsl_direct(void);

#ifdef __cplusplus
}
#endif

#endif /* VEDUTA_H */
