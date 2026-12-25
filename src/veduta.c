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
#define VD_MIN_SCALE 1e-6f
#define VD_FOV_HELPER_MAX_DEG 178.0f

static const vd_projection_info projection_infos[VD_PROJECTION_COUNT] = {
    { "rectilinear", 178.0f, 0.0f, 0u },
    { "panini", 358.0f, 1.0f, VD_INFO_ANTIPODE },
    { "stereographic", 358.0f, 1.5f, VD_INFO_ANTIPODE },
    { "mercator", 360.0f, 2.0f, VD_INFO_POLES | VD_INFO_SEAM },
    { "equirectangular", 360.0f, 2.0f, VD_INFO_POLES | VD_INFO_SEAM },
};

static float clampf(float value, float lo, float hi)
{
    if (isnan(value) || value < lo) return lo;
    if (value > hi) return hi;
    return value;
}

static float sanitize_hfov(float hfov_deg)
{
    if (isnan(hfov_deg)) return 90.0f;
    return clampf(hfov_deg, VD_MIN_HFOV_DEG, VD_MAX_HFOV_DEG);
}

static float sanitize_aspect(float aspect)
{
    if (isnan(aspect)) return VD_MIN_ASPECT;
    return clampf(aspect, VD_MIN_ASPECT, VD_MAX_ASPECT);
}

static float sanitize_blend(float blend)
{
    if (isnan(blend)) return 0.0f;
    return clampf(blend, 0.0f, 1.0f);
}

static int valid_projection(vd_projection projection)
{
    return (int)projection >= 0 && projection < VD_PROJECTION_COUNT;
}

static int valid_scale(float scale)
{
    return isfinite(scale) && scale >= VD_MIN_SCALE;
}

static int projector_is_valid(const vd_projector *projector)
{
    if (projector == NULL) return 0;
    if (!valid_projection(projector->projection_a) ||
        !valid_projection(projector->projection_b)) {
        return 0;
    }
    if (!isfinite(projector->blend) ||
        projector->blend < 0.0f || projector->blend > 1.0f) {
        return 0;
    }
    if (!isfinite(projector->hfov_deg) ||
        projector->hfov_deg < VD_MIN_HFOV_DEG ||
        projector->hfov_deg > VD_MAX_HFOV_DEG) {
        return 0;
    }
    if (!isfinite(projector->aspect) ||
        projector->aspect < VD_MIN_ASPECT ||
        projector->aspect > VD_MAX_ASPECT) {
        return 0;
    }
    for (int i = 0; i < 4; i++) {
        if (!valid_scale(projector->scale[i])) return 0;
    }
    return 1;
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
    float h = clampf(sanitize_hfov(hfov_deg), VD_MIN_HFOV_DEG, VD_FOV_HELPER_MAX_DEG);
    h *= VD_DEG2RAD;
    float v = 2.0f * atanf(tanf(h * 0.5f) / sanitize_aspect(aspect));
    return clampf(v * VD_RAD2DEG, VD_MIN_HFOV_DEG, VD_FOV_HELPER_MAX_DEG);
}

float vd_vfov_to_hfov(float vfov_deg, float aspect)
{
    float v = clampf(sanitize_hfov(vfov_deg), VD_MIN_HFOV_DEG, VD_FOV_HELPER_MAX_DEG);
    v *= VD_DEG2RAD;
    float h = 2.0f * atanf(tanf(v * 0.5f) * sanitize_aspect(aspect));
    return clampf(h * VD_RAD2DEG, VD_MIN_HFOV_DEG, VD_FOV_HELPER_MAX_DEG);
}

static float sanitize_vfov(float vfov_deg)
{
    if (isnan(vfov_deg)) return 90.0f;
    return clampf(vfov_deg, VD_MIN_VFOV_DEG, VD_MAX_VFOV_DEG);
}

static vd_projection projection_or_rectilinear(vd_projection projection)
{
    return valid_projection(projection) ? projection : VD_RECTILINEAR;
}

float vd_projection_hfov_to_vfov(
    vd_projection projection,
    float hfov_deg,
    float aspect)
{
    projection = projection_or_rectilinear(projection);
    float scale = vd_projection_scale(projection, hfov_deg);
    float y = scale / sanitize_aspect(aspect);
    float vfov;

    switch (projection) {
    case VD_STEREOGRAPHIC:
        vfov = 4.0f * atanf(y);
        break;
    case VD_MERCATOR:
        vfov = 4.0f * atanf(tanhf(y * 0.5f));
        break;
    case VD_EQUIRECTANGULAR:
        vfov = 2.0f * fminf(y, VD_PI * 0.5f);
        break;
    case VD_PANINI:
    case VD_RECTILINEAR:
    default:
        vfov = 2.0f * atanf(y);
        break;
    }

    return clampf(vfov * VD_RAD2DEG, VD_MIN_VFOV_DEG, VD_MAX_VFOV_DEG);
}

float vd_projection_vfov_to_hfov(
    vd_projection projection,
    float vfov_deg,
    float aspect)
{
    projection = projection_or_rectilinear(projection);
    const vd_projection_info *info = vd_projection_info_get(projection);
    float aspect_safe = sanitize_aspect(aspect);
    float vfov = sanitize_vfov(vfov_deg);
    float vfov_rad = vfov * VD_DEG2RAD;
    float scale;

    switch (projection) {
    case VD_STEREOGRAPHIC:
        if (vfov >= VD_MAX_VFOV_DEG) return info->max_hfov_deg;
        scale = tanf(vfov_rad * 0.25f) * aspect_safe;
        if (!isfinite(scale)) return info->max_hfov_deg;
        return clampf(4.0f * atanf(scale) * VD_RAD2DEG,
                      VD_MIN_HFOV_DEG, info->max_hfov_deg);
    case VD_MERCATOR: {
        if (vfov >= 180.0f) return info->max_hfov_deg;
        float t = tanf(vfov_rad * 0.25f);
        if (!isfinite(t) || t >= 1.0f) return info->max_hfov_deg;
        float y = 2.0f * atanhf(t);
        scale = y * aspect_safe;
        if (!isfinite(scale)) return info->max_hfov_deg;
        return clampf(2.0f * scale * VD_RAD2DEG,
                      VD_MIN_HFOV_DEG, info->max_hfov_deg);
    }
    case VD_EQUIRECTANGULAR:
        if (vfov > 180.0f) return info->max_hfov_deg;
        scale = (vfov_rad * 0.5f) * aspect_safe;
        return clampf(2.0f * scale * VD_RAD2DEG,
                      VD_MIN_HFOV_DEG, info->max_hfov_deg);
    case VD_PANINI:
        if (vfov >= 180.0f) return info->max_hfov_deg;
        scale = tanf(vfov_rad * 0.5f) * aspect_safe;
        if (!isfinite(scale)) return info->max_hfov_deg;
        return clampf(4.0f * atanf(scale * 0.5f) * VD_RAD2DEG,
                      VD_MIN_HFOV_DEG, info->max_hfov_deg);
    case VD_RECTILINEAR:
    default:
        if (vfov >= 180.0f) return info->max_hfov_deg;
        scale = tanf(vfov_rad * 0.5f) * aspect_safe;
        if (!isfinite(scale)) return info->max_hfov_deg;
        return clampf(2.0f * atanf(scale) * VD_RAD2DEG,
                      VD_MIN_HFOV_DEG, info->max_hfov_deg);
    }
}

float vd_projection_scale(vd_projection projection, float hfov_deg)
{
    if (!valid_projection(projection)) projection = VD_RECTILINEAR;
    const vd_projection_info *info = vd_projection_info_get(projection);
    float hfov = fminf(sanitize_hfov(hfov_deg), info->max_hfov_deg);
    float f = hfov * VD_DEG2RAD;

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
    projector.blend = sanitize_blend(blend);
    projector.hfov_deg = sanitize_hfov(hfov_deg);
    projector.aspect = sanitize_aspect(aspect);
    projector.scale[0] = vd_projection_scale(VD_RECTILINEAR, projector.hfov_deg);
    projector.scale[1] = vd_projection_scale(VD_PANINI, projector.hfov_deg);
    projector.scale[2] = vd_projection_scale(VD_STEREOGRAPHIC, projector.hfov_deg);
    projector.scale[3] = vd_projection_scale(VD_MERCATOR, projector.hfov_deg);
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

/* Smoothstep easing from 0 at segment start to 1 at segment end. Zero slope
 * at both ends keeps transitions continuous across the auto breakpoints. */
static float auto_blend_weight(float linear)
{
    float t = clampf(linear, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

vd_projector vd_projector_auto(float hfov_deg, float aspect)
{
    float hfov = sanitize_hfov(hfov_deg);
    if (hfov < VD_AUTO_RECTILINEAR_MAX_HFOV) {
        return make_projector(VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, hfov, aspect);
    }
    if (hfov < VD_AUTO_PANINI_MAX_HFOV) {
        float t = (hfov - VD_AUTO_RECTILINEAR_MAX_HFOV) /
            (VD_AUTO_PANINI_MAX_HFOV - VD_AUTO_RECTILINEAR_MAX_HFOV);
        return make_projector(VD_RECTILINEAR, VD_PANINI, auto_blend_weight(t), hfov, aspect);
    }
    if (hfov < VD_AUTO_MERCATOR_MAX_HFOV) {
        float t = (hfov - VD_AUTO_PANINI_MAX_HFOV) /
            (VD_AUTO_MERCATOR_MAX_HFOV - VD_AUTO_PANINI_MAX_HFOV);
        return make_projector(VD_PANINI, VD_MERCATOR, auto_blend_weight(t), hfov, aspect);
    }
    return make_projector(VD_MERCATOR, VD_MERCATOR, 0.0f, hfov, aspect);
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
    if (!projector_is_valid(projector)) return 0.0f;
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
 * and output is a unit forward-positive (x right, y up, z forward) ray.
 * Returns 0 when outside the domain or when intermediate math overflows.
 */
static int inverse_component(
    vd_projection projection,
    float cx,
    float cy,
    float scale,
    float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    if (!isfinite(cx) || !isfinite(cy) || !valid_scale(scale)) return 0;

    switch (projection) {
    case VD_RECTILINEAR: {
        float x = cx * scale;
        float y = cy * scale;
        if (!isfinite(x) || !isfinite(y)) return 0;
        float sum = 1.0f + x * x + y * y;
        if (!isfinite(sum) || sum <= 0.0f) return 0;
        float inv = 1.0f / sqrtf(sum);
        out[0] = x * inv;
        out[1] = y * inv;
        out[2] = inv;
        break;
    }
    case VD_PANINI: {
        float x = cx * scale;
        float y = cy * scale;
        if (!isfinite(x) || !isfinite(y)) return 0;
        float k = x * x * 0.25f;
        float s = 1.0f + k;
        float sum = s * s + y * y;
        if (!isfinite(k) || !isfinite(s) || !isfinite(sum) || sum <= 0.0f) return 0;
        float inv = 1.0f / sqrtf(sum);
        out[0] = x * inv;
        out[1] = y * inv;
        out[2] = (1.0f - k) * inv;
        break;
    }
    case VD_STEREOGRAPHIC: {
        float x = cx * scale;
        float y = cy * scale;
        if (!isfinite(x) || !isfinite(y)) return 0;
        float r2 = x * x + y * y;
        float denom = 1.0f + r2;
        if (!isfinite(r2) || !isfinite(denom) || denom <= 0.0f) return 0;
        float inv = 1.0f / denom;
        out[0] = 2.0f * x * inv;
        out[1] = 2.0f * y * inv;
        out[2] = (1.0f - r2) * inv;
        break;
    }
    case VD_MERCATOR: {
        float lon = cx * scale;
        float merc_y = cy * scale;
        if (!isfinite(lon) || !isfinite(merc_y)) return 0;
        float sh = sinhf(merc_y);
        float sum = 1.0f + sh * sh;
        if (!isfinite(sh) || !isfinite(sum) || sum <= 0.0f) return 0;
        float inv = 1.0f / sqrtf(sum);
        out[0] = sinf(lon) * inv;
        out[1] = sh * inv;
        out[2] = cosf(lon) * inv;
        break;
    }
    case VD_EQUIRECTANGULAR: {
        float lon = cx * scale;
        float lat = cy * scale;
        if (!isfinite(lon) || !isfinite(lat)) return 0;
        if (fabsf(lon) > VD_PI || fabsf(lat) > VD_PI * 0.5f) return 0;
        float cl = cosf(lat);
        out[0] = sinf(lon) * cl;
        out[1] = sinf(lat);
        out[2] = cosf(lon) * cl;
        break;
    }
    default:
        return 0;
    }

    if (!isfinite(out[0]) || !isfinite(out[1]) || !isfinite(out[2])) {
        out[0] = out[1] = out[2] = 0.0f;
        return 0;
    }
    return 1;
}

/* Inverse mapping for the projector's resolved projection or blend.
 * A single projection returns a unit forward-positive ray; a blend returns
 * an unnormalized convex mix that callers normalize or treat as
 * scale-invariant. Returns 0 when out of domain. */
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
    if (!inverse_component(a, cx, cy, projector_scale_for(projector, a), ra)) {
        out[0] = out[1] = out[2] = 0.0f;
        return 0;
    }
    if (!inverse_component(b, cx, cy, projector_scale_for(projector, b), rb)) {
        out[0] = out[1] = out[2] = 0.0f;
        return 0;
    }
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
    if (!projector_is_valid(projector)) return VD_INVALID;
    if (!isfinite(ndc_x) || !isfinite(ndc_y)) return VD_INVALID;

    float cx = ndc_x;
    float cy = ndc_y / projector->aspect;
    if (!isfinite(cy)) return VD_INVALID;

    float ray[3];
    if (!mix_ray_fwd(projector, cx, cy, ray)) return VD_INVALID;
    if (!isfinite(ray[0]) || !isfinite(ray[1]) || !isfinite(ray[2])) return VD_INVALID;

    float len = sqrtf(ray[0] * ray[0] + ray[1] * ray[1] + ray[2] * ray[2]);
    if (!isfinite(len) || len < VD_EPS) return VD_INVALID;

    float nx = ray[0] / len;
    float ny = ray[1] / len;
    float nz = -ray[2] / len;
    if (!isfinite(nx) || !isfinite(ny) || !isfinite(nz)) return VD_INVALID;

    out_xyz[0] = nx;
    out_xyz[1] = ny;
    out_xyz[2] = nz;
    return VD_OK;
}

/* Scale an arbitrary finite nonzero vector robustly to unit length. Scaling
 * by the largest component first avoids underflow/overflow for tiny or huge
 * magnitudes, so forward mapping is magnitude-invariant. */
static int normalize3(const float in[3], float out[3])
{
    if (!isfinite(in[0]) || !isfinite(in[1]) || !isfinite(in[2])) return 0;
    float m = fmaxf(fabsf(in[0]), fmaxf(fabsf(in[1]), fabsf(in[2])));
    if (!(m > 0.0f) || !isfinite(m)) return 0;
    float x = in[0] / m;
    float y = in[1] / m;
    float z = in[2] / m;
    float len = sqrtf(x * x + y * y + z * z);
    if (!isfinite(len) || len < VD_EPS) return 0;
    out[0] = x / len;
    out[1] = y / len;
    out[2] = z / len;
    return 1;
}

/*
 * Forward mapping for a single projection. Input is a forward-positive
 * vector (x right, y up, z forward), the opposite z convention from public
 * camera-local coordinates. Output is unscaled display coordinates c, before
 * the y aspect multiply.
 */
static vd_status forward_component(
    const vd_projector *projector,
    vd_projection projection,
    const float p[3],
    float *out_cx,
    float *out_cy)
{
    if (out_cx != NULL) *out_cx = 0.0f;
    if (out_cy != NULL) *out_cy = 0.0f;
    if (!valid_projection(projection) || out_cx == NULL || out_cy == NULL) {
        return VD_INVALID;
    }

    float q[3];
    if (!normalize3(p, q)) return VD_INVALID;
    float px = q[0];
    float py = q[1];
    float pz = q[2];

    float s = projector_scale_for(projector, projection);
    if (!valid_scale(s)) return VD_INVALID;

    float cx = 0.0f;
    float cy = 0.0f;
    switch (projection) {
    case VD_RECTILINEAR:
        if (!(pz > VD_EPS)) return VD_BEHIND;
        cx = (px / pz) / s;
        cy = (py / pz) / s;
        break;
    case VD_PANINI: {
        float r = sqrtf(px * px + pz * pz);
        float den = r + pz;
        if (!isfinite(r) || !(den > VD_EPS)) return VD_INVALID;
        cx = (2.0f * px / den) / s;
        cy = (2.0f * py / den) / s;
        break;
    }
    case VD_STEREOGRAPHIC: {
        float den = 1.0f + pz;
        if (!(den > VD_EPS)) return VD_INVALID;
        cx = (px / den) / s;
        cy = (py / den) / s;
        break;
    }
    case VD_MERCATOR: {
        float r = sqrtf(px * px + pz * pz);
        if (!isfinite(r) || !(r > VD_EPS)) return VD_INVALID;
        cx = atan2f(px, pz) / s;
        cy = asinhf(py / r) / s;
        break;
    }
    case VD_EQUIRECTANGULAR: {
        float r = sqrtf(px * px + pz * pz);
        if (!isfinite(r)) return VD_INVALID;
        if (r < VD_EPS) r = VD_EPS;
        cx = ((px == 0.0f && pz == 0.0f) ? 0.0f : atan2f(px, pz)) / s;
        cy = atan2f(py, r) / s;
        break;
    }
    default:
        return VD_INVALID;
    }

    if (!isfinite(cx) || !isfinite(cy)) return VD_INVALID;
    *out_cx = cx;
    *out_cy = cy;
    return VD_OK;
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
    if (!(ul >= VD_EPS)) {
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
 * parallel to the target forward-positive direction. Returns VD_OK on
 * success. */
static vd_status forward_blend(
    const vd_projector *projector,
    const float p[3],
    float *out_cx,
    float *out_cy)
{
    float t[3];
    if (!normalize3(p, t)) return VD_INVALID;

    vd_projection a = projector->projection_a;
    vd_projection b = projector->projection_b;
    float u[3], v[3];
    tangent_basis(t, u, v);

    float c_x = 0.0f;
    float c_y = 0.0f;
    vd_status init_status = forward_component(projector, a, t, &c_x, &c_y);
    if (init_status != VD_OK) {
        init_status = forward_component(projector, b, t, &c_x, &c_y);
    }
    /* A blended lens is not a pure rectilinear map; if neither component can
     * seed the Newton solve (including a point behind one rectilinear side),
     * report the blended failure as invalid rather than order-dependent. */
    if (init_status != VD_OK) return VD_INVALID;

    const float eps = 1e-3f;
    for (int iteration = 0; iteration < 8; iteration++) {
        float f0[3];
        if (!mix_ray_fwd(projector, c_x, c_y, f0)) return VD_INVALID;
        float r0 = dot3(f0, u);
        float r1 = dot3(f0, v);
        if (!isfinite(r0) || !isfinite(r1)) return VD_INVALID;
        if (fabsf(r0) + fabsf(r1) < 1e-7f) break;

        float fx[3], fy[3];
        if (!mix_ray_fwd(projector, c_x + eps, c_y, fx)) return VD_INVALID;
        if (!mix_ray_fwd(projector, c_x, c_y + eps, fy)) return VD_INVALID;

        float j00 = (dot3(fx, u) - r0) / eps;
        float j10 = (dot3(fx, v) - r1) / eps;
        float j01 = (dot3(fy, u) - r0) / eps;
        float j11 = (dot3(fy, v) - r1) / eps;
        float det = j00 * j11 - j01 * j10;
        if (!isfinite(det) || fabsf(det) < 1e-12f) return VD_INVALID;

        float dx = (-j11 * r0 + j01 * r1) / det;
        float dy = (j10 * r0 - j00 * r1) / det;
        if (!isfinite(dx) || !isfinite(dy)) return VD_INVALID;

        /* Mild damping keeps extreme off-screen vertices well behaved. */
        float step = fabsf(dx) + fabsf(dy);
        if (!isfinite(step)) return VD_INVALID;
        if (step > 1.0f) {
            dx /= step;
            dy /= step;
        }
        c_x += dx;
        c_y += dy;
        if (!isfinite(c_x) || !isfinite(c_y)) return VD_INVALID;
    }

    float check[3];
    if (!mix_ray_fwd(projector, c_x, c_y, check)) return VD_INVALID;
    float res = fabsf(dot3(check, u)) + fabsf(dot3(check, v));
    if (!isfinite(res) || res > 1e-3f) return VD_INVALID;

    *out_cx = c_x;
    *out_cy = c_y;
    return VD_OK;
}

/* Forward mapping through the resolved projection or blend. p is a raw
 * forward-positive vector (x right, y up, z forward). */
static vd_status forward_selected(
    const vd_projector *projector,
    const float p[3],
    float *out_cx,
    float *out_cy)
{
    if (projector->blend <= 0.0f || projector->projection_a == projector->projection_b) {
        return forward_component(projector, projector->projection_a, p, out_cx, out_cy);
    }
    if (projector->blend >= 1.0f) {
        return forward_component(projector, projector->projection_b, p, out_cx, out_cy);
    }
    return forward_blend(projector, p, out_cx, out_cy);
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
    if (!projector_is_valid(projector) || out_ndc_x == NULL || out_ndc_y == NULL) {
        return VD_INVALID;
    }
    if (!isfinite(x) || !isfinite(y) || !isfinite(z)) return VD_INVALID;

    float p[3] = { x, y, -z };
    float cx, cy;
    vd_status status = forward_selected(projector, p, &cx, &cy);
    if (status != VD_OK) return status;

    float ndc_x = cx;
    float ndc_y = cy * projector->aspect;
    if (!isfinite(ndc_x) || !isfinite(ndc_y)) return VD_INVALID;

    *out_ndc_x = ndc_x;
    *out_ndc_y = ndc_y;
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
    if (out_clip_xyzw == NULL) return VD_INVALID;
    out_clip_xyzw[0] = out_clip_xyzw[1] = out_clip_xyzw[2] = out_clip_xyzw[3] = 0.0f;
    if (!projector_is_valid(projector)) return VD_INVALID;
    if (!isfinite(view_x) || !isfinite(view_y) || !isfinite(view_z)) return VD_INVALID;
    if (!isfinite(near_plane) || !isfinite(far_plane)) return VD_INVALID;
    if (!(near_plane > 0.0f) || !(far_plane > near_plane)) return VD_INVALID;

    float depth = -view_z;
    if (!(depth > 0.0f)) return VD_BEHIND;

    float ndc_x, ndc_y;
    vd_status status = vd_project_direction(projector, view_x, view_y, view_z, &ndc_x, &ndc_y);
    if (status != VD_OK) return status;

    float far_plus_near = far_plane + near_plane;
    float far_minus_near = far_plane - near_plane;
    float clip_x = ndc_x * depth;
    float clip_y = ndc_y * depth;
    float clip_z = depth * (far_plus_near / far_minus_near) -
        (2.0f * far_plane * near_plane) / far_minus_near;
    if (!isfinite(clip_x) || !isfinite(clip_y) ||
        !isfinite(clip_z) || !isfinite(depth)) {
        return VD_INVALID;
    }

    out_clip_xyzw[0] = clip_x;
    out_clip_xyzw[1] = clip_y;
    out_clip_xyzw[2] = clip_z;
    out_clip_xyzw[3] = depth;
    return VD_OK;
}

static int direct_mapping_grid_safe(const vd_projector *projector)
{
    const int steps = VD_DIRECT_GRID_STEPS;
    for (int iy = 0; iy <= steps; iy++) {
        float ndc_y = (float)iy / (float)steps * 2.0f - 1.0f;
        for (int ix = 0; ix <= steps; ix++) {
            float ndc_x = (float)ix / (float)steps * 2.0f - 1.0f;
            float ray[3];
            if (vd_screen_to_ray(projector, ndc_x, ndc_y, ray) != VD_OK) return 0;
            /* Direct rasterization clips on a positive w plane; every display
             * ray must point clearly forward so no geometry wraps behind. */
            if (!(-ray[2] > VD_DIRECT_MIN_FORWARD_Z)) return 0;

            float out_x, out_y;
            if (vd_project_direction(projector, ray[0], ray[1], ray[2], &out_x, &out_y) != VD_OK) {
                return 0;
            }
            if (!isfinite(out_x) || !isfinite(out_y)) return 0;
            if (fabsf(out_x - ndc_x) > VD_DIRECT_ROUNDTRIP_TOL ||
                fabsf(out_y - ndc_y) > VD_DIRECT_ROUNDTRIP_TOL) {
                return 0;
            }
        }
    }
    return 1;
}

int vd_projector_direct_supported(const vd_projector *projector)
{
    if (!projector_is_valid(projector)) return 0;

    /* Untessellated clip interpolation is exact only for rectilinear
     * projection; nonlinear and blended lenses use the tessellated path or
     * the inverse-ray warp fallback. */
    if (vd_projector_curvature(projector) > 0.0f) return 0;
    return direct_mapping_grid_safe(projector);
}

int vd_projector_direct_mapping_supported(const vd_projector *projector)
{
    if (!projector_is_valid(projector)) return 0;
    return direct_mapping_grid_safe(projector);
}
