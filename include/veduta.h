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
 */

#ifndef VEDUTA_H
#define VEDUTA_H

#ifdef __cplusplus
extern "C" {
#endif

#define VD_VERSION_MAJOR 0
#define VD_VERSION_MINOR 1
#define VD_VERSION_PATCH 0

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
    VD_INVALID = 2  /* undefined: seam, singularity, or out of domain */
} vd_status;

/* Projection domain hints (bit flags in vd_projection_info.flags). */
#define VD_INFO_SEAM 1u      /* has a horizontal wrap seam */
#define VD_INFO_ANTIPODE 2u  /* singular opposite the view axis */
#define VD_INFO_POLES 4u     /* vertical poles reach infinity or pinch */

/* Auto lens curve breakpoints, in degrees of horizontal FOV. */
#define VD_AUTO_RECTILINEAR_MAX_HFOV 90.0f
#define VD_AUTO_PANINI_MAX_HFOV 160.0f
#define VD_AUTO_MERCATOR_MAX_HFOV 300.0f

/* Projection metadata. `curvature` is a tessellation hint: relative
 * curvature of a flat surface under the lens, 0 for rectilinear; higher
 * values want denser subdivision near the camera. It is not a required
 * mesh resolution. */
typedef struct vd_projection_info {
    const char *name;
    float max_hfov_deg; /* supported horizontal FOV ceiling, in degrees */
    float curvature;    /* tessellation hint; 0 for rectilinear */
    unsigned flags;     /* VD_INFO_* bits */
} vd_projection_info;

/* Description of a projection. Never returns NULL for a valid enum value. */
const vd_projection_info *vd_projection_info_get(vd_projection projection);

/* Field-of-view conversion between horizontal and vertical angles. */
float vd_hfov_to_vfov(float hfov_deg, float aspect);
float vd_vfov_to_hfov(float vfov_deg, float aspect);

/* Screen-to-ray scales (radians of projection space per NDC unit before
 * aspect), clamped to each projection's supported field of view. */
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
 * stereographic, and linear (Mercator/equirectangular) scales. */
typedef struct vd_projector {
    vd_projection projection_a;
    vd_projection projection_b;
    float blend;
    float hfov_deg;
    float aspect;
    float scale[4];
} vd_projector;

/* Resolve a projector from a lens configuration. A NULL lens resolves the
 * auto curve at 90 degrees horizontal FOV. */
vd_projector vd_projector_init(const vd_lens_config *lens, float aspect);

/* Build a projector directly from two projections and a blend weight.
 * Invalid projection values fall back to rectilinear; blend is clamped. */
vd_projector vd_projector_create(
    vd_projection projection_a,
    vd_projection projection_b,
    float blend,
    float hfov_deg,
    float aspect);

/* Build a projector for the auto Flex FOV curve. */
vd_projector vd_projector_auto(float hfov_deg, float aspect);

/* Blend-weighted curvature hint for the resolved projector. */
float vd_projector_curvature(const vd_projector *projector);

/* Inverse mapping: display NDC -> unit camera-local ray (forward is -z).
 * Returns VD_INVALID (and a zero ray) where the lens is undefined. */
vd_status vd_screen_to_ray(
    const vd_projector *projector,
    float ndc_x,
    float ndc_y,
    float out_xyz[3]);

/* Forward mapping: camera-local direction (forward is -z) -> display NDC.
 * Magnitude is ignored. Pure projections are closed form; blended
 * projections use a short Newton solve of the inverse mapping. */
vd_status vd_project_direction(
    const vd_projector *projector,
    float x,
    float y,
    float z,
    float *out_ndc_x,
    float *out_ndc_y);

/* Forward mapping to OpenGL clip space for a camera-local view-space point.
 * Returns VD_BEHIND when the point is not in front of the camera. */
vd_status vd_project_clip(
    const vd_projector *projector,
    float view_x,
    float view_y,
    float view_z,
    float near_plane,
    float far_plane,
    float out_clip_xyzw[4]);

/* Returns 1 when the lens is safe for a direct native-resolution raster
 * pass over the display: the resolved projection is purely rectilinear,
 * every display ray points forward, and the forward mapping round-trips
 * without crossing a seam or singularity. Nonlinear and blended lenses are
 * never direct-safe because off-screen vertices do not map linearly through
 * homogeneous clip space; use the inverse-ray warp fallback instead. */
int vd_projector_direct_supported(const vd_projector *projector);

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
 */
const char *vd_glsl_ray(void);
const char *vd_glsl_direct(void);

#ifdef __cplusplus
}
#endif

#endif /* VEDUTA_H */
