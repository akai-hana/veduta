/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Veduta - nonlinear camera projections for C99 and GLSL 330.
 *
 * Conventions: NDC is OpenGL style (x right, y up); camera-local/view space
 * has z backward (forward is -z). Angles are degrees; horizontal FOV is
 * display width, and projector aspect gives the NDC y extent.
 *
 * Constructors sanitize inputs: NaN hfov -> 90 (clamp [1, 360]), NaN aspect ->
 * VD_MIN_ASPECT (clamp [VD_MIN_ASPECT, VD_MAX_ASPECT]), NaN blend -> 0
 * (clamp [0, 1]), invalid projection -> rectilinear, invalid lens mode -> OFF.
 * Mapping functions reject manually malformed projectors with VD_INVALID.
 */

#ifndef VEDUTA_H
#define VEDUTA_H

#ifdef __cplusplus
extern "C" {
#endif

#define VD_VERSION_MAJOR 1
#define VD_VERSION_MINOR 0
#define VD_VERSION_PATCH 0

/* Sanitization bounds; GLSL enforces the same runtime ranges. */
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
    VD_LENS_AUTO = 1,   /* rectilinear -> Panini -> Mercator */
    VD_LENS_MANUAL = 2  /* blend projection_a into projection_b */
} vd_lens_mode;

typedef enum vd_status {
    VD_OK = 0,
    VD_BEHIND = 1,  /* point/direction is behind the camera */
    VD_INVALID = 2  /* bad input, undefined domain, seam, or singularity */
} vd_status;

/* Projection domain hint flags (vd_projection_info.flags). */
#define VD_INFO_SEAM 1u      /* horizontal wrap seam */
#define VD_INFO_ANTIPODE 2u  /* singular opposite the view axis */
#define VD_INFO_POLES 4u     /* poles reach infinity or pinch */

/* Auto-lens breakpoints (degrees of horizontal FOV). Each segment uses
 * smoothstep for continuous blend value and slope. Boundary ownership:
 * < 90 rectilinear, [90, 160) rectilinear->Panini, [160, 300)
 * Panini->Mercator, >= 300 Mercator. */
#define VD_AUTO_RECTILINEAR_MAX_HFOV 90.0f
#define VD_AUTO_PANINI_MAX_HFOV 160.0f
#define VD_AUTO_MERCATOR_MAX_HFOV 300.0f

/* Direct-raster support heuristic constants (see direct_supported). */
#define VD_DIRECT_GRID_STEPS 8
#define VD_DIRECT_MIN_FORWARD_Z 0.05f
#define VD_DIRECT_ROUNDTRIP_TOL 2e-3f

/* Projection metadata with static lifetime. curvature is a relative
 * tessellation hint (0 for rectilinear), not a required mesh resolution.
 * Never returns NULL; invalid enums return the rectilinear entry. */
typedef struct vd_projection_info {
    const char *name;
    float max_hfov_deg;
    float curvature;
    unsigned flags; /* VD_INFO_* bits */
} vd_projection_info;

const vd_projection_info *vd_projection_info_get(vd_projection projection);

/* Rectilinear pinhole FOV conversions, not projection-aware. Angles clamp to
 * [1, 178] degrees, aspect is sanitized, and NaN angles become 90. */
float vd_hfov_to_vfov(float hfov_deg, float aspect);
float vd_vfov_to_hfov(float vfov_deg, float aspect);

/* Projection-aware FOV conversion at a display aspect:
 *   rectilinear/Panini: vfov = 2 atan(scale / aspect)
 *   stereographic:      vfov = 4 atan(scale / aspect)
 *   Mercator:           vfov = 4 atan(tanh(scale / (2*aspect)))
 *   equirectangular:    latitude extent; includes at most 180 degrees
 * Invalid projections fall back to rectilinear. Inputs sanitize as above
 * (hfov [1, 360], vfov [0.001, 360], aspect [0.001, 1000]; NaN -> 90).
 * hfov clamps to the projection's max; outputs are finite and positive.
 * vfov_to_hfov returns the projection max when vfov saturates the projection
 * (>= 180 for rectilinear/Panini/Mercator, >= 360 for stereographic, > 180
 * for equirectangular); other results clamp to [1, projection max]. */
float vd_projection_hfov_to_vfov(
    vd_projection projection,
    float hfov_deg,
    float aspect);
float vd_projection_vfov_to_hfov(
    vd_projection projection,
    float vfov_deg,
    float aspect);

/* Radians of projection space per NDC unit before aspect; sanitizes hfov and
 * caps it at the projection maximum. Invalid projections -> rectilinear. */
float vd_projection_scale(vd_projection projection, float hfov_deg);

/* Lens settings resolved by vd_projector_init. */
typedef struct vd_lens_config {
    vd_lens_mode mode;
    float fov_deg; /* display horizontal FOV */
    vd_projection projection_a;
    vd_projection projection_b;
    float blend; /* 0 = A, 1 = B */
} vd_lens_config;

/* Resolved projector; cheap to copy and reuse on CPU or upload to GLSL.
 * scale[0..3] = (rectilinear, Panini, stereographic, linear Mercator/equirect).
 * Constructors produce valid finite fields. A manually mutated projector must
 * keep valid projections, finite blend in [0, 1], hfov/aspect in range, and
 * all scales finite and >= 1e-6. */
typedef struct vd_projector {
    vd_projection projection_a;
    vd_projection projection_b;
    float blend;
    float hfov_deg;
    float aspect;
    float scale[4];
} vd_projector;

/* Resolve a lens config. NULL -> auto at 90 degrees; invalid mode -> OFF. */
vd_projector vd_projector_init(const vd_lens_config *lens, float aspect);

/* Build from two projections and a blend; sanitizes invalid inputs. */
vd_projector vd_projector_create(
    vd_projection projection_a,
    vd_projection projection_b,
    float blend,
    float hfov_deg,
    float aspect);

/* Build a projector for the auto lens curve. */
vd_projector vd_projector_auto(float hfov_deg, float aspect);

/* Blend-weighted curvature hint; returns 0 for NULL or malformed projectors. */
float vd_projector_curvature(const vd_projector *projector);

/* Display NDC -> unit camera-local ray (forward -z). Returns VD_OK or
 * VD_INVALID (bad projector/input, out of domain, overflow) and zeroes out on
 * failure. out must not alias inputs. */
vd_status vd_screen_to_ray(
    const vd_projector *projector,
    float ndc_x,
    float ndc_y,
    float out_xyz[3]);

/* Camera-local direction -> display NDC; magnitude is ignored. Pure
 * rectilinear directions at/behind the camera return VD_BEHIND. Invalid
 * input/projector, nonlinear singularities, and failed blends return
 * VD_INVALID. On non-OK both outputs are zeroed; they must not alias inputs. */
vd_status vd_project_direction(
    const vd_projector *projector,
    float x,
    float y,
    float z,
    float *out_ndc_x,
    float *out_ndc_y);

/* Camera-local view position -> OpenGL clip space. Requires finite near > 0
 * and far > near (else VD_INVALID); -view_z <= 0 returns VD_BEHIND. x/y are
 * nonlinear for nonlinear lenses (tessellate); depth is standard OpenGL
 * clip-space depth. On non-OK all outputs are zeroed; they must not alias
 * inputs or each other. */
vd_status vd_project_clip(
    const vd_projector *projector,
    float view_x,
    float view_y,
    float view_z,
    float near_plane,
    float far_plane,
    float out_clip_xyzw[4]);

/* 1 if untessellated direct raster is safe: rectilinear lens, all sampled
 * display rays forward, and grid round-trip within tolerance. Heuristic over
 * a (VD_DIRECT_GRID_STEPS+1)^2 grid on NDC [-1,1]: requires
 * -ray.z > VD_DIRECT_MIN_FORWARD_Z and error <= VD_DIRECT_ROUNDTRIP_TOL.
 * Nonlinear/blended lenses return 0; tessellate or use inverse warp.
 * NULL/malformed -> 0. */
int vd_projector_direct_supported(const vd_projector *projector);

/* 1 if the same grid maps finitely and round-trips regardless of curvature.
 * For direct vertex clipping of tessellated nonlinear geometry; still
 * tessellate enough, handle BEHIND/INVALID vertices, and avoid seams or
 * singularities outside the sampled display region. NULL/malformed -> 0. */
int vd_projector_direct_mapping_supported(const vd_projector *projector);

/* GLSL 330 snippets; state is passed explicitly (no uniforms):
 *
 *   vd_glsl_ray():
 *     vec3 vd_screen_to_ray(vec2 ndc, float aspect, vec4 scales,
 *                           ivec2 projections, float blend);
 *
 *   vd_glsl_direct() (requires vd_glsl_ray() first):
 *     vec2 vd_forward_ndc(vec3 dir, float aspect, vec4 scales,
 *                         ivec2 projections, float blend);
 *     vec4 vd_direct_clip(vec3 view_pos, float aspect, vec4 scales,
 *                         ivec2 projections, float blend,
 *                         float near_plane, float far_plane);
 *
 * scales = (rectilinear, Panini, stereographic, linear) from
 * vd_projector.scale; projections = (A, B) indices.
 *
 * Contract:
 *   - Concatenate vd_glsl_ray() then vd_glsl_direct().
 *   - GLSL validates passed values (aspects, finite scales >= 1e-6,
 *     projections, blend, near/far) like C; hfov_deg is not a parameter.
 *     Malformed inputs/domains return zero sentinels instead of NaN/Inf.
 *   - vd_screen_to_ray returns vec3(0) on failure; valid results are unit.
 *   - vd_forward_ndc returns vec2(0) on failure, which is also valid on the
 *     optical axis; use C status when that distinction matters.
 *   - vd_direct_clip returns vec4(0) on failure. Test for it and
 *     discard/degenerate the primitive or substitute an off-frustum position;
 *     do not rely on uploading w = 0.
 *   - vd_forward_ndc ignores direction magnitude. vd_direct_clip normalizes
 *     direction for x/y NDC, but x/y/w depend on view-space depth and z also
 *     depends on depth; normalize positions if magnitude-independent output
 *     is required.
 */
const char *vd_glsl_ray(void);
const char *vd_glsl_direct(void);

#ifdef __cplusplus
}
#endif

#endif /* VEDUTA_H */
