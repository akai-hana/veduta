/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Veduta core: projection selection, inverse/forward mapping, and clipping.
 */

#include "veduta.h"

#include <math.h>
#include <stddef.h>

#define VD_PI 3.14159265358979323846f
#define VD_DEG2RAD (VD_PI / 180.0f)
#define VD_RAD2DEG (180.0f / VD_PI)
#define VD_EPS 1e-6f
#define VD_MIN_FOV_DEG 1.0f
#define VD_MAX_FOV_DEG 178.0f
#define VD_MIN_ASPECT 0.001f

static const vd_projection_info projection_infos[VD_PROJECTION_COUNT] = {
    { "rectilinear", 178.0f, 0.0f, 0u },
    { "panini", 358.0f, 1.0f, VD_INFO_ANTIPODE },
    { "stereographic", 358.0f, 1.5f, VD_INFO_ANTIPODE },
    { "mercator", 360.0f, 2.0f, VD_INFO_POLES | VD_INFO_SEAM },
    { "equirectangular", 360.0f, 2.0f, VD_INFO_POLES | VD_INFO_SEAM },
};

static float clampf(float value, float lo, float hi)
{
    if (value < lo) return lo;
    if (value > hi) return hi;
    return value;
}

static float sanitize_aspect(float aspect)
{
    return aspect > VD_MIN_ASPECT ? aspect : VD_MIN_ASPECT;
}

static int valid_projection(vd_projection projection)
{
    return (int)projection >= 0 && projection < VD_PROJECTION_COUNT;
}

/* Look up the precomputed scale stored for one projection slot. */
static float projector_scale_for(const vd_projector *projector, vd_projection projection)
{
    switch (projection) {
    case VD_RECTILINEAR: return projector->scale[0];
    case VD_PANINI: return projector->scale[1];
    case VD_STEREOGRAPHIC: return projector->scale[2];
    case VD_MERCATOR:
    case VD_EQUIRECTANGULAR: return projector->scale[3];
    default: return projector->scale[0];
    }
}

const vd_projection_info *vd_projection_info_get(vd_projection projection)
{
    if (!valid_projection(projection)) return &projection_infos[VD_RECTILINEAR];
    return &projection_infos[projection];
}

float vd_hfov_to_vfov(float hfov_deg, float aspect)
{
    float h = clampf(hfov_deg, VD_MIN_FOV_DEG, VD_MAX_FOV_DEG) * VD_DEG2RAD;
    float v = 2.0f * atanf(tanf(h * 0.5f) / sanitize_aspect(aspect));
    return clampf(v * VD_RAD2DEG, VD_MIN_FOV_DEG, VD_MAX_FOV_DEG);
}

float vd_vfov_to_hfov(float vfov_deg, float aspect)
{
    float v = clampf(vfov_deg, VD_MIN_FOV_DEG, VD_MAX_FOV_DEG) * VD_DEG2RAD;
    float h = 2.0f * atanf(tanf(v * 0.5f) * sanitize_aspect(aspect));
    return clampf(h * VD_RAD2DEG, VD_MIN_FOV_DEG, VD_MAX_FOV_DEG);
}

float vd_projection_scale(vd_projection projection, float hfov_deg)
{
    const vd_projection_info *info = vd_projection_info_get(projection);
    float f = fminf(hfov_deg, info->max_hfov_deg) * VD_DEG2RAD;

    switch (projection) {
    case VD_PANINI:
        return 2.0f * tanf(f * 0.25f);
    case VD_STEREOGRAPHIC:
        return tanf(f * 0.25f);
    case VD_MERCATOR:
    case VD_EQUIRECTANGULAR:
        return f * 0.5f;
    case VD_RECTILINEAR:
    default:
        return tanf(f * 0.5f);
    }
}

static vd_projector make_projector(
    vd_projection projection_a,
    vd_projection projection_b,
    float blend,
    float hfov_deg,
    float aspect)
{
    vd_projector projector;
    if (!valid_projection(projection_a)) projection_a = VD_RECTILINEAR;
    if (!valid_projection(projection_b)) projection_b = VD_RECTILINEAR;

    projector.projection_a = projection_a;
    projector.projection_b = projection_b;
    projector.blend = clampf(blend, 0.0f, 1.0f);
    projector.hfov_deg = hfov_deg;
    projector.aspect = sanitize_aspect(aspect);
    projector.scale[0] = vd_projection_scale(VD_RECTILINEAR, hfov_deg);
    projector.scale[1] = vd_projection_scale(VD_PANINI, hfov_deg);
    projector.scale[2] = vd_projection_scale(VD_STEREOGRAPHIC, hfov_deg);
    projector.scale[3] = vd_projection_scale(VD_MERCATOR, hfov_deg);
    return projector;
}

vd_projector vd_projector_create(
    vd_projection projection_a,
    vd_projection projection_b,
    float blend,
    float hfov_deg,
    float aspect)
{
    return make_projector(projection_a, projection_b, blend, hfov_deg, aspect);
}

/* Eases the blend weight from 0 at segment start (linear == 0) to 1 at
 * segment end (linear == 1). */
static float auto_blend_weight(float linear)
{
    float centered = linear - 1.0f;
    return 1.0f - centered * centered;
}

vd_projector vd_projector_auto(float hfov_deg, float aspect)
{
    if (hfov_deg < VD_AUTO_RECTILINEAR_MAX_HFOV) {
        return make_projector(VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, hfov_deg, aspect);
    }
    if (hfov_deg < VD_AUTO_PANINI_MAX_HFOV) {
        float t = (hfov_deg - VD_AUTO_RECTILINEAR_MAX_HFOV) /
            (VD_AUTO_PANINI_MAX_HFOV - VD_AUTO_RECTILINEAR_MAX_HFOV);
        return make_projector(VD_RECTILINEAR, VD_PANINI, auto_blend_weight(t), hfov_deg, aspect);
    }
    if (hfov_deg < VD_AUTO_MERCATOR_MAX_HFOV) {
        float t = (hfov_deg - VD_AUTO_PANINI_MAX_HFOV) /
            (VD_AUTO_MERCATOR_MAX_HFOV - VD_AUTO_PANINI_MAX_HFOV);
        return make_projector(VD_PANINI, VD_MERCATOR, auto_blend_weight(t), hfov_deg, aspect);
    }
    return make_projector(VD_MERCATOR, VD_MERCATOR, 0.0f, hfov_deg, aspect);
}

vd_projector vd_projector_init(const vd_lens_config *lens, float aspect)
{
    if (lens == NULL) return vd_projector_auto(90.0f, aspect);

    switch (lens->mode) {
    case VD_LENS_AUTO:
        return vd_projector_auto(lens->fov_deg, aspect);
    case VD_LENS_MANUAL:
        return make_projector(
            lens->projection_a,
            lens->projection_b,
            lens->blend,
            lens->fov_deg,
            aspect);
    case VD_LENS_OFF:
    default:
        return make_projector(VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, lens->fov_deg, aspect);
    }
}

float vd_projector_curvature(const vd_projector *projector)
{
    if (projector == NULL) return 0.0f;
    float curvature_a = vd_projection_info_get(projector->projection_a)->curvature;
    float curvature_b = vd_projection_info_get(projector->projection_b)->curvature;
    if (projector->blend <= 0.0f || projector->projection_a == projector->projection_b) {
        return curvature_a;
    }
    if (projector->blend >= 1.0f) return curvature_b;
    return curvature_a + (curvature_b - curvature_a) * projector->blend;
}

/*
 * Inverse mapping for one projection. Input c is unscaled display coordinates
 * and output is a forward-positive (x right, y up, z forward) unnormalized
 * ray. Returns 0 when the projection is outside its domain.
 */
static int inverse_component(
    vd_projection projection,
    float cx,
    float cy,
    float scale,
    float out[3])
{
    switch (projection) {
    case VD_RECTILINEAR: {
        float x = cx * scale;
        float y = cy * scale;
        float inv = 1.0f / sqrtf(1.0f + x * x + y * y);
        out[0] = x * inv;
        out[1] = y * inv;
        out[2] = inv;
        return 1;
    }
    case VD_PANINI: {
        float x = cx * scale;
        float y = cy * scale;
        float k = x * x * 0.25f;
        float s = 1.0f + k;
        float inv = 1.0f / sqrtf(s * s + y * y);
        out[0] = x * inv;
        out[1] = y * inv;
        out[2] = (1.0f - k) * inv;
        return 1;
    }
    case VD_STEREOGRAPHIC: {
        float x = cx * scale;
        float y = cy * scale;
        float r2 = x * x + y * y;
        float inv = 1.0f / (1.0f + r2);
        out[0] = 2.0f * x * inv;
        out[1] = 2.0f * y * inv;
        out[2] = (1.0f - r2) * inv;
        return 1;
    }
    case VD_MERCATOR: {
        float lon = cx * scale;
        float sh = sinhf(cy * scale);
        float inv = 1.0f / sqrtf(1.0f + sh * sh);
        out[0] = sinf(lon) * inv;
        out[1] = sh * inv;
        out[2] = cosf(lon) * inv;
        return 1;
    }
    case VD_EQUIRECTANGULAR: {
        float lon = cx * scale;
        float lat = cy * scale;
        if (fabsf(lon) > VD_PI || fabsf(lat) > VD_PI * 0.5f) {
            out[0] = out[1] = out[2] = 0.0f;
            return 0;
        }
        float cl = cosf(lat);
        out[0] = sinf(lon) * cl;
        out[1] = sinf(lat);
        out[2] = cosf(lon) * cl;
        return 1;
    }
    default:
        out[0] = out[1] = out[2] = 0.0f;
        return 0;
    }
}

/* Unnormalized inverse mapping for the projector's resolved projection or
 * blend. Output is a forward-positive ray. Returns 0 when out of domain. */
static int mix_ray_fwd(
    const vd_projector *projector,
    float cx,
    float cy,
    float out[3])
{
    vd_projection a = projector->projection_a;
    vd_projection b = projector->projection_b;
    float blend = projector->blend;

    if (blend <= 0.0f || a == b) {
        return inverse_component(a, cx, cy, projector_scale_for(projector, a), out);
    }
    if (blend >= 1.0f) {
        return inverse_component(b, cx, cy, projector_scale_for(projector, b), out);
    }

    float ra[3];
    float rb[3];
    if (!inverse_component(a, cx, cy, projector_scale_for(projector, a), ra)) return 0;
    if (!inverse_component(b, cx, cy, projector_scale_for(projector, b), rb)) return 0;
    for (int i = 0; i < 3; i++) {
        out[i] = ra[i] + (rb[i] - ra[i]) * blend;
    }
    return 1;
}

vd_status vd_screen_to_ray(
    const vd_projector *projector,
    float ndc_x,
    float ndc_y,
    float out_xyz[3])
{
    if (out_xyz == NULL) return VD_INVALID;
    out_xyz[0] = out_xyz[1] = out_xyz[2] = 0.0f;
    if (projector == NULL) return VD_INVALID;

    float cx = ndc_x;
    float cy = ndc_y / sanitize_aspect(projector->aspect);
    float ray[3];
    if (!mix_ray_fwd(projector, cx, cy, ray)) {
        return VD_INVALID;
    }

    float len = sqrtf(ray[0] * ray[0] + ray[1] * ray[1] + ray[2] * ray[2]);
    if (len < VD_EPS) return VD_INVALID;

    out_xyz[0] = ray[0] / len;
    out_xyz[1] = ray[1] / len;
    out_xyz[2] = -ray[2] / len;
    return VD_OK;
}

/*
 * Forward mapping for a single projection. Input is camera-local view space
 * (forward is -z). Output is unscaled display coordinates c, before the y
 * aspect multiply.
 */
static vd_status forward_component(
    const vd_projector *projector,
    vd_projection projection,
    float x,
    float y,
    float z,
    float *out_cx,
    float *out_cy)
{
    float px = x;
    float py = y;
    float pz = -z;
    float len2 = px * px + py * py + pz * pz;
    if (len2 < VD_EPS * VD_EPS) return VD_INVALID;

    switch (projection) {
    case VD_RECTILINEAR: {
        if (pz <= VD_EPS) return VD_BEHIND;
        float s = projector->scale[0];
        *out_cx = (px / pz) / s;
        *out_cy = (py / pz) / s;
        return VD_OK;
    }
    case VD_PANINI: {
        float r = sqrtf(px * px + pz * pz);
        float den = r + pz;
        if (den <= VD_EPS) return VD_INVALID;
        float s = projector->scale[1];
        *out_cx = (2.0f * px / den) / s;
        *out_cy = (2.0f * py / den) / s;
        return VD_OK;
    }
    case VD_STEREOGRAPHIC: {
        float len = sqrtf(len2);
        float den = len + pz;
        if (den <= VD_EPS) return VD_INVALID;
        float s = projector->scale[2];
        *out_cx = (px / den) / s;
        *out_cy = (py / den) / s;
        return VD_OK;
    }
    case VD_MERCATOR: {
        float r = sqrtf(px * px + pz * pz);
        if (r <= VD_EPS * sqrtf(len2)) return VD_INVALID;
        float s = projector->scale[3];
        *out_cx = atan2f(px, pz) / s;
        *out_cy = asinhf(py / r) / s;
        return VD_OK;
    }
    case VD_EQUIRECTANGULAR: {
        float r = sqrtf(px * px + pz * pz);
        float s = projector->scale[3];
        *out_cx = atan2f(px, pz) / s;
        *out_cy = atan2f(py, r) / s;
        return VD_OK;
    }
    default:
        return VD_INVALID;
    }
}

/* Build an orthonormal basis (u, v) perpendicular to the unit vector t. */
static void tangent_basis(const float t[3], float u[3], float v[3])
{
    float h[3] = { 0.0f, 0.0f, 1.0f };
    if (fabsf(t[2]) >= 0.9f) {
        h[0] = 1.0f;
        h[2] = 0.0f;
    }
    /* u = normalize(cross(t, h)) */
    float ux = t[1] * h[2] - t[2] * h[1];
    float uy = t[2] * h[0] - t[0] * h[2];
    float uz = t[0] * h[1] - t[1] * h[0];
    float ul = sqrtf(ux * ux + uy * uy + uz * uz);
    if (ul < VD_EPS) {
        u[0] = 1.0f; u[1] = 0.0f; u[2] = 0.0f;
    } else {
        u[0] = ux / ul; u[1] = uy / ul; u[2] = uz / ul;
    }
    /* v = cross(t, u) */
    v[0] = t[1] * u[2] - t[2] * u[1];
    v[1] = t[2] * u[0] - t[0] * u[2];
    v[2] = t[0] * u[1] - t[1] * u[0];
}

static float dot3(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* Solve the blended inverse mapping for c such that mix(ray_a, ray_b) is
 * parallel to the target camera-local direction. Returns VD_OK on success. */
static vd_status forward_blend(
    const vd_projector *projector,
    float x,
    float y,
    float z,
    float *out_cx,
    float *out_cy)
{
    float len = sqrtf(x * x + y * y + z * z);
    if (len < VD_EPS) return VD_INVALID;

    vd_projection a = projector->projection_a;
    vd_projection b = projector->projection_b;

    /* Target in forward-positive coordinates. */
    float t[3] = { x / len, y / len, -z / len };
    float u[3], v[3];
    tangent_basis(t, u, v);

    float c_x = 0.0f;
    float c_y = 0.0f;
    vd_status init_status = forward_component(projector, a, x, y, z, &c_x, &c_y);
    if (init_status != VD_OK) {
        init_status = forward_component(projector, b, x, y, z, &c_x, &c_y);
    }
    if (init_status != VD_OK) return init_status;

    const float eps = 1e-3f;
    for (int iteration = 0; iteration < 8; iteration++) {
        float f0[3];
        if (!mix_ray_fwd(projector, c_x, c_y, f0)) return VD_INVALID;
        float r0 = dot3(f0, u);
        float r1 = dot3(f0, v);
        if (fabsf(r0) + fabsf(r1) < 1e-7f) break;

        float fx[3], fy[3];
        if (!mix_ray_fwd(projector, c_x + eps, c_y, fx)) return VD_INVALID;
        if (!mix_ray_fwd(projector, c_x, c_y + eps, fy)) return VD_INVALID;

        float j00 = (dot3(fx, u) - r0) / eps;
        float j10 = (dot3(fx, v) - r1) / eps;
        float j01 = (dot3(fy, u) - r0) / eps;
        float j11 = (dot3(fy, v) - r1) / eps;
        float det = j00 * j11 - j01 * j10;
        if (fabsf(det) < 1e-12f) return VD_INVALID;

        float dx = (-j11 * r0 + j01 * r1) / det;
        float dy = (j10 * r0 - j00 * r1) / det;
        /* Mild damping keeps extreme off-screen vertices well behaved. */
        float step = fabsf(dx) + fabsf(dy);
        if (step > 1.0f) {
            dx /= step;
            dy /= step;
        }
        c_x += dx;
        c_y += dy;
    }

    float check[3];
    if (!mix_ray_fwd(projector, c_x, c_y, check)) return VD_INVALID;
    float res = fabsf(dot3(check, u)) + fabsf(dot3(check, v));
    if (res > 1e-3f) return VD_INVALID;

    *out_cx = c_x;
    *out_cy = c_y;
    return VD_OK;
}

/* Forward mapping through the resolved projection or blend. */
static vd_status forward_selected(
    const vd_projector *projector,
    float x,
    float y,
    float z,
    float *out_cx,
    float *out_cy)
{
    if (projector->blend <= 0.0f || projector->projection_a == projector->projection_b) {
        return forward_component(projector, projector->projection_a, x, y, z, out_cx, out_cy);
    }
    if (projector->blend >= 1.0f) {
        return forward_component(projector, projector->projection_b, x, y, z, out_cx, out_cy);
    }
    return forward_blend(projector, x, y, z, out_cx, out_cy);
}

vd_status vd_project_direction(
    const vd_projector *projector,
    float x,
    float y,
    float z,
    float *out_ndc_x,
    float *out_ndc_y)
{
    if (out_ndc_x != NULL) *out_ndc_x = 0.0f;
    if (out_ndc_y != NULL) *out_ndc_y = 0.0f;
    if (projector == NULL || out_ndc_x == NULL || out_ndc_y == NULL) return VD_INVALID;

    float cx, cy;
    vd_status status = forward_selected(projector, x, y, z, &cx, &cy);
    if (status != VD_OK) return status;

    *out_ndc_x = cx;
    *out_ndc_y = cy * sanitize_aspect(projector->aspect);
    return VD_OK;
}

vd_status vd_project_clip(
    const vd_projector *projector,
    float view_x,
    float view_y,
    float view_z,
    float near_plane,
    float far_plane,
    float out_clip_xyzw[4])
{
    if (projector == NULL || out_clip_xyzw == NULL) return VD_INVALID;
    out_clip_xyzw[0] = out_clip_xyzw[1] = out_clip_xyzw[2] = out_clip_xyzw[3] = 0.0f;

    float depth = -view_z;
    if (depth <= 0.0f) return VD_BEHIND;

    float ndc_x, ndc_y;
    vd_status status = vd_project_direction(projector, view_x, view_y, view_z, &ndc_x, &ndc_y);
    if (status != VD_OK) return status;

    float far_plus_near = far_plane + near_plane;
    float far_minus_near = far_plane - near_plane;
    if (fabsf(far_minus_near) < VD_EPS) return VD_INVALID;

    out_clip_xyzw[0] = ndc_x * depth;
    out_clip_xyzw[1] = ndc_y * depth;
    out_clip_xyzw[2] = depth * (far_plus_near / far_minus_near) -
        (2.0f * far_plane * near_plane) / far_minus_near;
    out_clip_xyzw[3] = depth;
    return VD_OK;
}

int vd_projector_direct_supported(const vd_projector *projector)
{
    if (projector == NULL) return 0;

    /* Direct clip interpolation is exact only for rectilinear projection;
     * nonlinear and blended lenses need the inverse-ray warp fallback. */
    if (vd_projector_curvature(projector) > 0.0f) return 0;

    const int steps = 8;
    for (int iy = 0; iy <= steps; iy++) {
        float ndc_y = (float)iy / (float)steps * 2.0f - 1.0f;
        for (int ix = 0; ix <= steps; ix++) {
            float ndc_x = (float)ix / (float)steps * 2.0f - 1.0f;
            float ray[3];
            if (vd_screen_to_ray(projector, ndc_x, ndc_y, ray) != VD_OK) return 0;
            /* Direct rasterization clips on a positive w plane; every display
             * ray must point clearly forward so no geometry wraps behind. */
            if (-ray[2] <= 0.05f) return 0;

            float out_x, out_y;
            if (vd_project_direction(projector, ray[0], ray[1], ray[2], &out_x, &out_y) != VD_OK) {
                return 0;
            }
            if (fabsf(out_x - ndc_x) > 2e-3f || fabsf(out_y - ndc_y) > 2e-3f) return 0;
        }
    }
    return 1;
}
