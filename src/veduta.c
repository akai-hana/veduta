/* SPDX-License-Identifier: MPL-2.0 */
/* Veduta core: projection descriptors, mapping, validation, and clipping. */

#include "veduta.h"

#include <math.h>
#include <stddef.h>

#define VD_PI VD_INTERNAL_PI
#define VD_HALF_PI VD_INTERNAL_HALF_PI
#define VD_DEG2RAD (VD_PI / 180.0f)
#define VD_RAD2DEG (180.0f / VD_PI)

typedef struct vd_projection_ops {
    vd_projection_info info;
    vd_projection id;
    float (*hfov_scale)(float hfov_deg);
    float (*hfov_to_vfov)(float hfov_deg, float aspect);
    float (*vfov_to_hfov)(float vfov_deg, float aspect);
    int (*forward)(float scale, const float normalized[3], float out[2]);
    int (*inverse)(float scale, const float ndc[2], float out[3]);
} vd_projection_ops;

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

static float sanitize_vfov(float vfov_deg)
{
    if (isnan(vfov_deg)) return 90.0f;
    return clampf(vfov_deg, VD_MIN_VFOV_DEG, VD_MAX_VFOV_DEG);
}

static int valid_projection(vd_projection projection)
{
    return (int)projection >= 0 && (int)projection < VD_PROJ_COUNT;
}

static int finite3(const float v[3])
{
    return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]);
}

static int valid_scale(float scale)
{
    return isfinite(scale) && scale >= VD_INTERNAL_MIN_SCALE;
}

static int scaled_ndc(float scale, const float ndc[2], float *x, float *y)
{
    if (!valid_scale(scale) || !isfinite(ndc[0]) || !isfinite(ndc[1])) {
        return 0;
    }
    *x = ndc[0] * scale;
    *y = ndc[1] * scale;
    return isfinite(*x) && isfinite(*y);
}

static int scale_matches(float actual, float expected)
{
    if (!valid_scale(actual) || !isfinite(expected) || !valid_scale(expected)) {
        return 0;
    }
    float diff = fabsf(actual - expected);
    float tolerance = fmaxf(
        VD_INTERNAL_SCALE_ABS_TOL,
        VD_INTERNAL_SCALE_REL_TOL * fmaxf(1.0f, fabsf(expected)));
    return diff <= tolerance;
}

static vd_direct_support classify_direct_support(const vd_projector *projector);

/* Normalize by the maximum component first to avoid tiny/huge magnitude
 * overflow. */
static int normalize3(const float in[3], float out[3])
{
    if (!finite3(in)) return 0;
    float m = fmaxf(fabsf(in[0]), fmaxf(fabsf(in[1]), fabsf(in[2])));
    if (!(m > 0.0f) || !isfinite(m)) return 0;
    float x = in[0] / m;
    float y = in[1] / m;
    float z = in[2] / m;
    float len = sqrtf(x * x + y * y + z * z);
    if (!isfinite(len) || len < VD_INTERNAL_EPS) return 0;
    out[0] = x / len;
    out[1] = y / len;
    out[2] = z / len;
    return 1;
}

/* -------------------------------------------------------------------------- */
/* Rectilinear projection                                                     */
/* -------------------------------------------------------------------------- */

static float rectilinear_hfov_scale(float hfov_deg)
{
    float h = fminf(sanitize_hfov(hfov_deg), VD_PROJ_MAX_HFOV_RECTILINEAR);
    return tanf(h * VD_DEG2RAD * 0.5f);
}

static float rectilinear_hfov_to_vfov(float hfov_deg, float aspect)
{
    float y = rectilinear_hfov_scale(hfov_deg) / sanitize_aspect(aspect);
    float vfov = 2.0f * atanf(y);
    return clampf(vfov * VD_RAD2DEG, VD_MIN_VFOV_DEG, VD_MAX_VFOV_DEG);
}

static float rectilinear_vfov_to_hfov(float vfov_deg, float aspect)
{
    float vfov = sanitize_vfov(vfov_deg);
    float aspect_safe = sanitize_aspect(aspect);
    if (vfov >= 180.0f) return VD_PROJ_MAX_HFOV_RECTILINEAR;
    float scale = tanf(vfov * VD_DEG2RAD * 0.5f) * aspect_safe;
    if (!isfinite(scale)) return VD_PROJ_MAX_HFOV_RECTILINEAR;
    return clampf(2.0f * atanf(scale) * VD_RAD2DEG,
                  VD_MIN_HFOV_DEG, VD_PROJ_MAX_HFOV_RECTILINEAR);
}

static int rectilinear_inverse(float scale, const float ndc[2], float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    float x, y;
    if (!scaled_ndc(scale, ndc, &x, &y)) return 0;
    float sum = 1.0f + x * x + y * y;
    if (!isfinite(sum) || sum <= 0.0f) return 0;
    float inv = 1.0f / sqrtf(sum);
    out[0] = x * inv;
    out[1] = y * inv;
    out[2] = inv;
    return finite3(out);
}

static int rectilinear_forward(float scale, const float q[3], float out[2])
{
    out[0] = out[1] = 0.0f;
    if (!valid_scale(scale)) return VD_INVALID;
    if (!(q[2] > VD_INTERNAL_EPS)) return VD_BEHIND;
    float cx = (q[0] / q[2]) / scale;
    float cy = (q[1] / q[2]) / scale;
    if (!isfinite(cx) || !isfinite(cy)) return VD_INVALID;
    out[0] = cx;
    out[1] = cy;
    return VD_OK;
}

/* -------------------------------------------------------------------------- */
/* Panini projection                                                          */
/* -------------------------------------------------------------------------- */

static float panini_hfov_scale(float hfov_deg)
{
    float h = fminf(sanitize_hfov(hfov_deg), VD_PROJ_MAX_HFOV_PANINI);
    return 2.0f * tanf(h * VD_DEG2RAD * 0.25f);
}

static float panini_hfov_to_vfov(float hfov_deg, float aspect)
{
    float y = panini_hfov_scale(hfov_deg) / sanitize_aspect(aspect);
    float vfov = 2.0f * atanf(y);
    return clampf(vfov * VD_RAD2DEG, VD_MIN_VFOV_DEG, VD_MAX_VFOV_DEG);
}

static float panini_vfov_to_hfov(float vfov_deg, float aspect)
{
    float vfov = sanitize_vfov(vfov_deg);
    float aspect_safe = sanitize_aspect(aspect);
    if (vfov >= 180.0f) return VD_PROJ_MAX_HFOV_PANINI;
    float scale = tanf(vfov * VD_DEG2RAD * 0.5f) * aspect_safe;
    if (!isfinite(scale)) return VD_PROJ_MAX_HFOV_PANINI;
    return clampf(4.0f * atanf(scale * 0.5f) * VD_RAD2DEG,
                  VD_MIN_HFOV_DEG, VD_PROJ_MAX_HFOV_PANINI);
}

static int panini_inverse(float scale, const float ndc[2], float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    float x, y;
    if (!scaled_ndc(scale, ndc, &x, &y)) return 0;
    float k = x * x * 0.25f;
    float s = 1.0f + k;
    float sum = s * s + y * y;
    if (!isfinite(k) || !isfinite(s) || !isfinite(sum) || sum <= 0.0f) return 0;
    float inv = 1.0f / sqrtf(sum);
    out[0] = x * inv;
    out[1] = y * inv;
    out[2] = (1.0f - k) * inv;
    return finite3(out);
}

static int panini_forward(float scale, const float q[3], float out[2])
{
    out[0] = out[1] = 0.0f;
    if (!valid_scale(scale)) return VD_INVALID;
    float r = sqrtf(q[0] * q[0] + q[2] * q[2]);
    float den = r + q[2];
    if (!isfinite(r) || !(den > VD_INTERNAL_EPS)) return VD_INVALID;
    float cx = (2.0f * q[0] / den) / scale;
    float cy = (2.0f * q[1] / den) / scale;
    if (!isfinite(cx) || !isfinite(cy)) return VD_INVALID;
    out[0] = cx;
    out[1] = cy;
    return VD_OK;
}

/* -------------------------------------------------------------------------- */
/* Stereographic projection                                                   */
/* -------------------------------------------------------------------------- */

static float stereographic_hfov_scale(float hfov_deg)
{
    float h = fminf(sanitize_hfov(hfov_deg), VD_PROJ_MAX_HFOV_STEREOGRAPHIC);
    return tanf(h * VD_DEG2RAD * 0.25f);
}

static float stereographic_hfov_to_vfov(float hfov_deg, float aspect)
{
    float y = stereographic_hfov_scale(hfov_deg) / sanitize_aspect(aspect);
    float vfov = 4.0f * atanf(y);
    return clampf(vfov * VD_RAD2DEG, VD_MIN_VFOV_DEG, VD_MAX_VFOV_DEG);
}

static float stereographic_vfov_to_hfov(float vfov_deg, float aspect)
{
    float vfov = sanitize_vfov(vfov_deg);
    float aspect_safe = sanitize_aspect(aspect);
    if (vfov >= VD_MAX_VFOV_DEG) return VD_PROJ_MAX_HFOV_STEREOGRAPHIC;
    float scale = tanf(vfov * VD_DEG2RAD * 0.25f) * aspect_safe;
    if (!isfinite(scale)) return VD_PROJ_MAX_HFOV_STEREOGRAPHIC;
    return clampf(4.0f * atanf(scale) * VD_RAD2DEG,
                  VD_MIN_HFOV_DEG, VD_PROJ_MAX_HFOV_STEREOGRAPHIC);
}

static int stereographic_inverse(float scale, const float ndc[2], float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    float x, y;
    if (!scaled_ndc(scale, ndc, &x, &y)) return 0;
    float r2 = x * x + y * y;
    float denom = 1.0f + r2;
    if (!isfinite(r2) || !isfinite(denom) || denom <= 0.0f) return 0;
    float inv = 1.0f / denom;
    out[0] = 2.0f * x * inv;
    out[1] = 2.0f * y * inv;
    out[2] = (1.0f - r2) * inv;
    return finite3(out);
}

static int stereographic_forward(float scale, const float q[3], float out[2])
{
    out[0] = out[1] = 0.0f;
    if (!valid_scale(scale)) return VD_INVALID;
    float den = 1.0f + q[2];
    if (!(den > VD_INTERNAL_EPS)) return VD_INVALID;
    float cx = (q[0] / den) / scale;
    float cy = (q[1] / den) / scale;
    if (!isfinite(cx) || !isfinite(cy)) return VD_INVALID;
    out[0] = cx;
    out[1] = cy;
    return VD_OK;
}

/* -------------------------------------------------------------------------- */
/* Mercator projection                                                        */
/* -------------------------------------------------------------------------- */

static float mercator_hfov_scale(float hfov_deg)
{
    float h = fminf(sanitize_hfov(hfov_deg), VD_PROJ_MAX_HFOV_MERCATOR);
    return h * VD_DEG2RAD * 0.5f;
}

static float mercator_hfov_to_vfov(float hfov_deg, float aspect)
{
    float y = mercator_hfov_scale(hfov_deg) / sanitize_aspect(aspect);
    float vfov = 4.0f * atanf(tanhf(y * 0.5f));
    return clampf(vfov * VD_RAD2DEG, VD_MIN_VFOV_DEG, VD_MAX_VFOV_DEG);
}

static float mercator_vfov_to_hfov(float vfov_deg, float aspect)
{
    float vfov = sanitize_vfov(vfov_deg);
    float aspect_safe = sanitize_aspect(aspect);
    if (vfov >= 180.0f) return VD_PROJ_MAX_HFOV_MERCATOR;
    float t = tanf(vfov * VD_DEG2RAD * 0.25f);
    if (!isfinite(t) || t >= 1.0f) return VD_PROJ_MAX_HFOV_MERCATOR;
    float y = 2.0f * atanhf(t);
    float scale = y * aspect_safe;
    if (!isfinite(scale)) return VD_PROJ_MAX_HFOV_MERCATOR;
    return clampf(2.0f * scale * VD_RAD2DEG,
                  VD_MIN_HFOV_DEG, VD_PROJ_MAX_HFOV_MERCATOR);
}

static int mercator_inverse(float scale, const float ndc[2], float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    float lon, merc_y;
    if (!scaled_ndc(scale, ndc, &lon, &merc_y)) return 0;
    float sh = sinhf(merc_y);
    float sum = 1.0f + sh * sh;
    if (!isfinite(sh) || !isfinite(sum) || sum <= 0.0f) return 0;
    float inv = 1.0f / sqrtf(sum);
    out[0] = sinf(lon) * inv;
    out[1] = sh * inv;
    out[2] = cosf(lon) * inv;
    return finite3(out);
}

static int mercator_forward(float scale, const float q[3], float out[2])
{
    out[0] = out[1] = 0.0f;
    if (!valid_scale(scale)) return VD_INVALID;
    float r = sqrtf(q[0] * q[0] + q[2] * q[2]);
    if (!isfinite(r) || !(r > VD_INTERNAL_EPS)) return VD_INVALID;
    float cx = atan2f(q[0], q[2]) / scale;
    float cy = asinhf(q[1] / r) / scale;
    if (!isfinite(cx) || !isfinite(cy)) return VD_INVALID;
    out[0] = cx;
    out[1] = cy;
    return VD_OK;
}

/* -------------------------------------------------------------------------- */
/* Equirectangular projection                                                 */
/* -------------------------------------------------------------------------- */

static float equirectangular_hfov_scale(float hfov_deg)
{
    float h = fminf(sanitize_hfov(hfov_deg), VD_PROJ_MAX_HFOV_EQUIRECTANGULAR);
    return h * VD_DEG2RAD * 0.5f;
}

static float equirectangular_hfov_to_vfov(float hfov_deg, float aspect)
{
    float y = equirectangular_hfov_scale(hfov_deg) / sanitize_aspect(aspect);
    float vfov = 2.0f * fminf(y, VD_HALF_PI);
    return clampf(vfov * VD_RAD2DEG, VD_MIN_VFOV_DEG, VD_MAX_VFOV_DEG);
}

static float equirectangular_vfov_to_hfov(float vfov_deg, float aspect)
{
    float vfov = sanitize_vfov(vfov_deg);
    float aspect_safe = sanitize_aspect(aspect);
    if (vfov > 180.0f) return VD_PROJ_MAX_HFOV_EQUIRECTANGULAR;
    float scale = (vfov * VD_DEG2RAD * 0.5f) * aspect_safe;
    return clampf(2.0f * scale * VD_RAD2DEG,
                  VD_MIN_HFOV_DEG, VD_PROJ_MAX_HFOV_EQUIRECTANGULAR);
}

static int equirectangular_inverse(float scale, const float ndc[2], float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    float lon, lat;
    if (!scaled_ndc(scale, ndc, &lon, &lat)) return 0;
    if (fabsf(lon) > VD_PI || fabsf(lat) > VD_HALF_PI) return 0;
    float cl = cosf(lat);
    out[0] = sinf(lon) * cl;
    out[1] = sinf(lat);
    out[2] = cosf(lon) * cl;
    return finite3(out);
}

static int equirectangular_forward(float scale, const float q[3], float out[2])
{
    out[0] = out[1] = 0.0f;
    if (!valid_scale(scale)) return VD_INVALID;
    float r = sqrtf(q[0] * q[0] + q[2] * q[2]);
    if (!isfinite(r)) return VD_INVALID;
    if (r < VD_INTERNAL_EPS) r = VD_INTERNAL_EPS;
    float lon = (q[0] == 0.0f && q[2] == 0.0f) ? 0.0f : atan2f(q[0], q[2]);
    float cx = lon / scale;
    float cy = atan2f(q[1], r) / scale;
    if (!isfinite(cx) || !isfinite(cy)) return VD_INVALID;
    out[0] = cx;
    out[1] = cy;
    return VD_OK;
}

/* -------------------------------------------------------------------------- */
/* Equidistant fisheye projection                                              */
/* -------------------------------------------------------------------------- */

static float equidistant_hfov_scale(float hfov_deg)
{
    float h = fminf(sanitize_hfov(hfov_deg), VD_PROJ_MAX_HFOV_EQUIDISTANT);
    return h * VD_DEG2RAD * 0.5f;
}

static float equidistant_hfov_to_vfov(float hfov_deg, float aspect)
{
    float y = equidistant_hfov_scale(hfov_deg) / sanitize_aspect(aspect);
    float vfov = 2.0f * fminf(y, VD_PI);
    return clampf(vfov * VD_RAD2DEG, VD_MIN_VFOV_DEG, VD_MAX_VFOV_DEG);
}

static float equidistant_vfov_to_hfov(float vfov_deg, float aspect)
{
    float vfov = sanitize_vfov(vfov_deg);
    float scale = (vfov * VD_DEG2RAD * 0.5f) * sanitize_aspect(aspect);
    return clampf(2.0f * scale * VD_RAD2DEG,
                  VD_MIN_HFOV_DEG, VD_PROJ_MAX_HFOV_EQUIDISTANT);
}

static int equidistant_inverse(float scale, const float ndc[2], float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    float x, y;
    if (!scaled_ndc(scale, ndc, &x, &y)) return 0;
    float r2 = x * x + y * y;
    if (!isfinite(r2)) return 0;
    float r = sqrtf(r2);
    if (!(r <= VD_PI)) return 0;
    float sinc;
    if (r < 1e-4f) {
        sinc = 1.0f - r2 / 6.0f;
    } else {
        sinc = sinf(r) / r;
    }
    out[0] = x * sinc;
    out[1] = y * sinc;
    out[2] = cosf(r);
    return finite3(out);
}

static int equidistant_forward(float scale, const float q[3], float out[2])
{
    out[0] = out[1] = 0.0f;
    if (!valid_scale(scale)) return VD_INVALID;
    float rho = sqrtf(q[0] * q[0] + q[1] * q[1]);
    if (!isfinite(rho)) return VD_INVALID;
    float factor;
    if (rho <= VD_INTERNAL_EPS) {
        if (!(q[2] > VD_INTERNAL_EPS)) return VD_INVALID;
        factor = 1.0f;
    } else {
        float theta = atan2f(rho, q[2]);
        factor = theta / rho;
    }
    if (!isfinite(factor)) return VD_INVALID;
    float cx = (q[0] * factor) / scale;
    float cy = (q[1] * factor) / scale;
    if (!isfinite(cx) || !isfinite(cy)) return VD_INVALID;
    out[0] = cx;
    out[1] = cy;
    return VD_OK;
}

/* -------------------------------------------------------------------------- */
/* Equisolid fisheye projection                                               */
/* -------------------------------------------------------------------------- */

static float equisolid_hfov_scale(float hfov_deg)
{
    float h = fminf(sanitize_hfov(hfov_deg), VD_PROJ_MAX_HFOV_EQUISOLID);
    return 2.0f * sinf(h * VD_DEG2RAD * 0.25f);
}

static float equisolid_hfov_to_vfov(float hfov_deg, float aspect)
{
    float y = equisolid_hfov_scale(hfov_deg) / sanitize_aspect(aspect);
    float half_sine = fminf(y * 0.5f, 1.0f);
    float vfov = 4.0f * asinf(half_sine);
    return clampf(vfov * VD_RAD2DEG, VD_MIN_VFOV_DEG, VD_MAX_VFOV_DEG);
}

static float equisolid_vfov_to_hfov(float vfov_deg, float aspect)
{
    float vfov = sanitize_vfov(vfov_deg);
    float scale = 2.0f * sinf(vfov * VD_DEG2RAD * 0.25f) *
                  sanitize_aspect(aspect);
    if (scale >= 2.0f) return VD_PROJ_MAX_HFOV_EQUISOLID;
    float hfov = 4.0f * asinf(scale * 0.5f);
    return clampf(hfov * VD_RAD2DEG,
                  VD_MIN_HFOV_DEG, VD_PROJ_MAX_HFOV_EQUISOLID);
}

static int equisolid_inverse(float scale, const float ndc[2], float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    float x, y;
    if (!scaled_ndc(scale, ndc, &x, &y)) return 0;
    float r2 = x * x + y * y;
    if (!isfinite(r2) || r2 > 4.0f) return 0;
    float factor = sqrtf(fmaxf(0.0f, 1.0f - r2 * 0.25f));
    out[0] = x * factor;
    out[1] = y * factor;
    out[2] = 1.0f - r2 * 0.5f;
    return finite3(out);
}

static int equisolid_forward(float scale, const float q[3], float out[2])
{
    out[0] = out[1] = 0.0f;
    if (!valid_scale(scale)) return VD_INVALID;
    float rho = sqrtf(q[0] * q[0] + q[1] * q[1]);
    if (!isfinite(rho)) return VD_INVALID;
    float factor;
    if (rho <= VD_INTERNAL_EPS) {
        if (!(q[2] > VD_INTERNAL_EPS)) return VD_INVALID;
        factor = 1.0f;
    } else {
        float theta = atan2f(rho, q[2]);
        factor = 2.0f * sinf(theta * 0.5f) / rho;
    }
    if (!isfinite(factor)) return VD_INVALID;
    float cx = (q[0] * factor) / scale;
    float cy = (q[1] * factor) / scale;
    if (!isfinite(cx) || !isfinite(cy)) return VD_INVALID;
    out[0] = cx;
    out[1] = cy;
    return VD_OK;
}

/* One descriptor per projection: metadata, scale resolution, FOV conversion,
 * and forward/inverse math all dispatch through this table. */
static const vd_projection_ops projection_ops[VD_PROJ_COUNT] = {
    {
        .info = { "rectilinear", VD_PROJ_MAX_HFOV_RECTILINEAR, 0.0f, 0u },
        .id = VD_RECTILINEAR,
        .hfov_scale = rectilinear_hfov_scale,
        .hfov_to_vfov = rectilinear_hfov_to_vfov,
        .vfov_to_hfov = rectilinear_vfov_to_hfov,
        .forward = rectilinear_forward,
        .inverse = rectilinear_inverse,
    },
    {
        .info = { "panini", VD_PROJ_MAX_HFOV_PANINI, 1.0f, VD_INFO_ANTIPODE },
        .id = VD_PANINI,
        .hfov_scale = panini_hfov_scale,
        .hfov_to_vfov = panini_hfov_to_vfov,
        .vfov_to_hfov = panini_vfov_to_hfov,
        .forward = panini_forward,
        .inverse = panini_inverse,
    },
    {
        .info = { "stereographic", VD_PROJ_MAX_HFOV_STEREOGRAPHIC, 1.5f,
                  VD_INFO_ANTIPODE },
        .id = VD_STEREOGRAPHIC,
        .hfov_scale = stereographic_hfov_scale,
        .hfov_to_vfov = stereographic_hfov_to_vfov,
        .vfov_to_hfov = stereographic_vfov_to_hfov,
        .forward = stereographic_forward,
        .inverse = stereographic_inverse,
    },
    {
        .info = { "mercator", VD_PROJ_MAX_HFOV_MERCATOR, 2.0f,
                  VD_INFO_POLES | VD_INFO_SEAM },
        .id = VD_MERCATOR,
        .hfov_scale = mercator_hfov_scale,
        .hfov_to_vfov = mercator_hfov_to_vfov,
        .vfov_to_hfov = mercator_vfov_to_hfov,
        .forward = mercator_forward,
        .inverse = mercator_inverse,
    },
    {
        .info = { "equirectangular", VD_PROJ_MAX_HFOV_EQUIRECTANGULAR, 2.0f,
                  VD_INFO_POLES | VD_INFO_SEAM },
        .id = VD_EQUIRECTANGULAR,
        .hfov_scale = equirectangular_hfov_scale,
        .hfov_to_vfov = equirectangular_hfov_to_vfov,
        .vfov_to_hfov = equirectangular_vfov_to_hfov,
        .forward = equirectangular_forward,
        .inverse = equirectangular_inverse,
    },
    {
        .info = { "equidistant", VD_PROJ_MAX_HFOV_EQUIDISTANT, 2.0f,
                  VD_INFO_ANTIPODE },
        .id = VD_EQUIDISTANT,
        .hfov_scale = equidistant_hfov_scale,
        .hfov_to_vfov = equidistant_hfov_to_vfov,
        .vfov_to_hfov = equidistant_vfov_to_hfov,
        .forward = equidistant_forward,
        .inverse = equidistant_inverse,
    },
    {
        .info = { "equisolid", VD_PROJ_MAX_HFOV_EQUISOLID, 2.5f,
                  VD_INFO_ANTIPODE },
        .id = VD_EQUISOLID,
        .hfov_scale = equisolid_hfov_scale,
        .hfov_to_vfov = equisolid_hfov_to_vfov,
        .vfov_to_hfov = equisolid_vfov_to_hfov,
        .forward = equisolid_forward,
        .inverse = equisolid_inverse,
    },
};

static const vd_projection_ops *ops_for(vd_projection projection)
{
    if (!valid_projection(projection)) return NULL;
    return &projection_ops[(int)projection];
}

static const vd_projection_ops *ops_or_rectilinear(vd_projection projection)
{
    if (!valid_projection(projection)) return &projection_ops[VD_RECTILINEAR];
    return &projection_ops[(int)projection];
}

const vd_projection_info *vd_projection_info_get(vd_projection projection)
{
    return &ops_or_rectilinear(projection)->info;
}

float vd_projection_scale(vd_projection projection, float hfov_deg)
{
    return ops_or_rectilinear(projection)->hfov_scale(hfov_deg);
}

float vd_projection_hfov_to_vfov(
    vd_projection projection,
    float hfov_deg,
    float aspect)
{
    return ops_or_rectilinear(projection)->hfov_to_vfov(hfov_deg, aspect);
}

float vd_projection_vfov_to_hfov(
    vd_projection projection,
    float vfov_deg,
    float aspect)
{
    return ops_or_rectilinear(projection)->vfov_to_hfov(vfov_deg, aspect);
}

vd_projector vd_projector_create(
    vd_projection projection_a,
    vd_projection projection_b,
    float blend,
    float hfov_deg,
    float aspect)
{
    vd_projector projector;
    if (!valid_projection(projection_a)) projection_a = VD_RECTILINEAR;
    if (!valid_projection(projection_b)) projection_b = VD_RECTILINEAR;
    blend = sanitize_blend(blend);

    /* Canonical pair ordering makes (A, B, t) identical to (B, A, 1 - t). */
    if ((int)projection_a > (int)projection_b) {
        vd_projection swap = projection_a;
        projection_a = projection_b;
        projection_b = swap;
        blend = 1.0f - blend;
    }

    projector.projection_a = projection_a;
    projector.projection_b = projection_b;
    projector.blend = blend;
    projector.hfov_deg = sanitize_hfov(hfov_deg);
    projector.aspect = sanitize_aspect(aspect);
    projector.scale_a =
        ops_for(projection_a)->hfov_scale(projector.hfov_deg);
    projector.scale_b =
        ops_for(projection_b)->hfov_scale(projector.hfov_deg);
    projector.direct_support = classify_direct_support(&projector);
    return projector;
}

/* Smoothstep easing; zero slope at segment ends keeps auto transitions smooth. */
static float auto_blend_weight(float linear)
{
    float t = clampf(linear, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

vd_projector vd_projector_auto(float hfov_deg, float aspect)
{
    float hfov = sanitize_hfov(hfov_deg);
    if (hfov < VD_AUTO_RECTILINEAR_MAX_HFOV) {
        return vd_projector_create(VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, hfov, aspect);
    }
    if (hfov < VD_AUTO_PANINI_MAX_HFOV) {
        float t = (hfov - VD_AUTO_RECTILINEAR_MAX_HFOV) /
            (VD_AUTO_PANINI_MAX_HFOV - VD_AUTO_RECTILINEAR_MAX_HFOV);
        return vd_projector_create(VD_RECTILINEAR, VD_PANINI, auto_blend_weight(t),
                                   hfov, aspect);
    }
    if (hfov < VD_AUTO_MERCATOR_MAX_HFOV) {
        float t = (hfov - VD_AUTO_PANINI_MAX_HFOV) /
            (VD_AUTO_MERCATOR_MAX_HFOV - VD_AUTO_PANINI_MAX_HFOV);
        return vd_projector_create(VD_PANINI, VD_MERCATOR, auto_blend_weight(t),
                                   hfov, aspect);
    }
    return vd_projector_create(VD_MERCATOR, VD_MERCATOR, 0.0f, hfov, aspect);
}

static int projector_is_valid(const vd_projector *projector)
{
    if (projector == NULL) return 0;
    if (!valid_projection(projector->projection_a) ||
        !valid_projection(projector->projection_b)) {
        return 0;
    }
    if ((int)projector->projection_a > (int)projector->projection_b) return 0;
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
    float expected_a =
        ops_for(projector->projection_a)->hfov_scale(projector->hfov_deg);
    float expected_b =
        ops_for(projector->projection_b)->hfov_scale(projector->hfov_deg);
    if (!scale_matches(projector->scale_a, expected_a)) return 0;
    if (!scale_matches(projector->scale_b, expected_b)) return 0;
    if (projector->direct_support != VD_DIRECT_NONE &&
        projector->direct_support != VD_DIRECT_CONSTRAINED &&
        projector->direct_support != VD_DIRECT_FULL) {
        return 0;
    }
    return 1;
}

vd_status vd_projector_validate(const vd_projector *projector)
{
    return projector_is_valid(projector) ? VD_OK : VD_INVALID;
}

vd_status vd_projector_uniforms(
    const vd_projector *projector,
    vd_projection_uniforms *out)
{
    if (out == NULL) return VD_INVALID;
    *out = (vd_projection_uniforms){ 0 };
    if (!projector_is_valid(projector)) return VD_INVALID;

    out->aspect = projector->aspect;
    out->scale_a = projector->scale_a;
    out->scale_b = projector->scale_b;
    out->projection_a = (int)projector->projection_a;
    out->projection_b = (int)projector->projection_b;
    out->blend = projector->blend;
    return VD_OK;
}

static float active_scale(
    const vd_projector *projector,
    vd_projection projection)
{
    if (projection == projector->projection_a) return projector->scale_a;
    return projector->scale_b;
}

/* Inverse mapping for one projection: unscaled display coords -> unit
 * forward-positive ray (x right, y up, z forward). */
static int inverse_component(
    const vd_projector *projector,
    vd_projection projection,
    float cx,
    float cy,
    float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    const vd_projection_ops *ops = ops_for(projection);
    if (ops == NULL) return 0;
    float ndc[2] = { cx, cy };
    return ops->inverse(active_scale(projector, projection), ndc, out);
}

/* Resolve one projection or an unnormalized convex blend of both; returns 0
 * on domain failure. */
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
        return inverse_component(projector, a, cx, cy, out);
    }
    if (blend >= 1.0f) {
        return inverse_component(projector, b, cx, cy, out);
    }

    float ra[3];
    float rb[3];
    if (!inverse_component(projector, a, cx, cy, ra)) {
        out[0] = out[1] = out[2] = 0.0f;
        return 0;
    }
    if (!inverse_component(projector, b, cx, cy, rb)) {
        out[0] = out[1] = out[2] = 0.0f;
        return 0;
    }
    for (int i = 0; i < 3; i++) {
        out[i] = ra[i] + (rb[i] - ra[i]) * blend;
    }
    if (!finite3(out)) {
        out[0] = out[1] = out[2] = 0.0f;
        return 0;
    }
    return 1;
}

static vd_status screen_to_ray_impl(
    const vd_projector *projector,
    float ndc_x,
    float ndc_y,
    float out_xyz[3])
{
    out_xyz[0] = out_xyz[1] = out_xyz[2] = 0.0f;
    if (projector == NULL) return VD_INVALID;
    if (!isfinite(ndc_x) || !isfinite(ndc_y)) return VD_INVALID;

    float cx = ndc_x;
    float cy = ndc_y / projector->aspect;
    if (!isfinite(cy)) return VD_INVALID;

    float ray[3];
    if (!mix_ray_fwd(projector, cx, cy, ray)) return VD_INVALID;
    if (!finite3(ray)) return VD_INVALID;

    float len = sqrtf(ray[0] * ray[0] + ray[1] * ray[1] + ray[2] * ray[2]);
    if (!isfinite(len) || len < VD_INTERNAL_EPS) return VD_INVALID;

    float normalized[3] = {
        ray[0] / len,
        ray[1] / len,
        -ray[2] / len,
    };
    if (!finite3(normalized)) return VD_INVALID;

    out_xyz[0] = normalized[0];
    out_xyz[1] = normalized[1];
    out_xyz[2] = normalized[2];
    return VD_OK;
}

vd_status vd_screen_to_ray(
    const vd_projector *projector,
    float ndc_x,
    float ndc_y,
    float out_xyz[3])
{
    if (out_xyz == NULL) return VD_INVALID;
    return screen_to_ray_impl(projector, ndc_x, ndc_y, out_xyz);
}

vd_status vd_screen_to_ray_checked(
    const vd_projector *projector,
    float ndc_x,
    float ndc_y,
    float out_xyz[3])
{
    if (out_xyz == NULL) return VD_INVALID;
    if (!projector_is_valid(projector)) {
        out_xyz[0] = out_xyz[1] = out_xyz[2] = 0.0f;
        return VD_INVALID;
    }
    return screen_to_ray_impl(projector, ndc_x, ndc_y, out_xyz);
}

/* Forward mapping for one projection: forward-positive input (x right, y up,
 * z forward) -> unscaled display coords before y aspect scaling. */
static vd_status forward_component(
    const vd_projector *projector,
    vd_projection projection,
    const float p[3],
    float *out_cx,
    float *out_cy)
{
    if (out_cx != NULL) *out_cx = 0.0f;
    if (out_cy != NULL) *out_cy = 0.0f;
    const vd_projection_ops *ops = ops_for(projection);
    if (ops == NULL || out_cx == NULL || out_cy == NULL) {
        return VD_INVALID;
    }

    float q[3];
    if (!normalize3(p, q)) return VD_INVALID;
    float out[2] = { 0.0f, 0.0f };
    int status = ops->forward(active_scale(projector, projection), q, out);
    if (status != VD_OK) {
        out[0] = out[1] = 0.0f;
    }
    *out_cx = out[0];
    *out_cy = out[1];
    return (vd_status)status;
}

/* Build an orthonormal basis (u, v) perpendicular to the unit vector t. */
static void tangent_basis(const float t[3], float u[3], float v[3])
{
    float h[3] = { 0.0f, 0.0f, 1.0f };
    if (fabsf(t[2]) >= 0.9f) {
        h[0] = 1.0f;
        h[2] = 0.0f;
    }
    float ux = t[1] * h[2] - t[2] * h[1];
    float uy = t[2] * h[0] - t[0] * h[2];
    float uz = t[0] * h[1] - t[1] * h[0];
    float ul = sqrtf(ux * ux + uy * uy + uz * uz);
    if (!(ul >= VD_INTERNAL_EPS)) {
        u[0] = 1.0f; u[1] = 0.0f; u[2] = 0.0f;
    } else {
        u[0] = ux / ul; u[1] = uy / ul; u[2] = uz / ul;
    }
    v[0] = t[1] * u[2] - t[2] * u[1];
    v[1] = t[2] * u[0] - t[0] * u[2];
    v[2] = t[0] * u[1] - t[1] * u[0];
}

static float dot3(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* Newton solve for blended inverse mapping parallel to target direction. */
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
    if (init_status != VD_OK) return VD_INVALID;

    const float eps = VD_INTERNAL_BLEND_NEWTON_EPS;
    for (int iteration = 0;
         iteration < VD_INTERNAL_BLEND_MAX_ITERATIONS;
         iteration++) {
        float f0[3];
        if (!mix_ray_fwd(projector, c_x, c_y, f0)) return VD_INVALID;
        float r0 = dot3(f0, u);
        float r1 = dot3(f0, v);
        if (!isfinite(r0) || !isfinite(r1)) return VD_INVALID;
        if (fabsf(r0) + fabsf(r1) < VD_INTERNAL_BLEND_BREAK_RESIDUAL) break;

        float fx[3], fy[3];
        if (!mix_ray_fwd(projector, c_x + eps, c_y, fx)) return VD_INVALID;
        if (!mix_ray_fwd(projector, c_x, c_y + eps, fy)) return VD_INVALID;

        float j00 = (dot3(fx, u) - r0) / eps;
        float j10 = (dot3(fx, v) - r1) / eps;
        float j01 = (dot3(fy, u) - r0) / eps;
        float j11 = (dot3(fy, v) - r1) / eps;
        float det = j00 * j11 - j01 * j10;
        if (!isfinite(det) || fabsf(det) < VD_INTERNAL_BLEND_DET_MIN) {
            return VD_INVALID;
        }

        float dx = (-j11 * r0 + j01 * r1) / det;
        float dy = (j10 * r0 - j00 * r1) / det;
        if (!isfinite(dx) || !isfinite(dy)) return VD_INVALID;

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
    if (!isfinite(res) || res > VD_INTERNAL_BLEND_FINAL_RESIDUAL) {
        return VD_INVALID;
    }

    *out_cx = c_x;
    *out_cy = c_y;
    return VD_OK;
}

/* Forward mapping through the resolved projection or blend. */
static vd_status forward_selected(
    const vd_projector *projector,
    const float p[3],
    float *out_cx,
    float *out_cy)
{
    if (projector->blend <= 0.0f ||
        projector->projection_a == projector->projection_b) {
        return forward_component(projector, projector->projection_a, p,
                                 out_cx, out_cy);
    }
    if (projector->blend >= 1.0f) {
        return forward_component(projector, projector->projection_b, p,
                                 out_cx, out_cy);
    }
    return forward_blend(projector, p, out_cx, out_cy);
}

static vd_status project_direction_impl(
    const vd_projector *projector,
    float x,
    float y,
    float z,
    float *out_ndc_x,
    float *out_ndc_y)
{
    if (out_ndc_x != NULL) *out_ndc_x = 0.0f;
    if (out_ndc_y != NULL) *out_ndc_y = 0.0f;
    if (projector == NULL || out_ndc_x == NULL || out_ndc_y == NULL) {
        return VD_INVALID;
    }
    float p[3] = { x, y, -z };
    if (!finite3(p)) return VD_INVALID;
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

vd_status vd_project_direction(
    const vd_projector *projector,
    float x,
    float y,
    float z,
    float *out_ndc_x,
    float *out_ndc_y)
{
    return project_direction_impl(projector, x, y, z, out_ndc_x, out_ndc_y);
}

vd_status vd_project_direction_checked(
    const vd_projector *projector,
    float x,
    float y,
    float z,
    float *out_ndc_x,
    float *out_ndc_y)
{
    if (!projector_is_valid(projector)) {
        if (out_ndc_x != NULL) *out_ndc_x = 0.0f;
        if (out_ndc_y != NULL) *out_ndc_y = 0.0f;
        return VD_INVALID;
    }
    return project_direction_impl(projector, x, y, z, out_ndc_x, out_ndc_y);
}

static int depth_range_valid(vd_depth_range depth_range)
{
    return depth_range == VD_DEPTH_OPENGL ||
           depth_range == VD_DEPTH_ZERO_TO_ONE;
}

static vd_status depth_to_clip_z_impl(
    vd_depth_range depth_range,
    float depth,
    float near_plane,
    float far_plane,
    float *out_clip_z)
{
    if (!depth_range_valid(depth_range)) return VD_INVALID;
    if (!isfinite(depth) || !isfinite(near_plane) || !isfinite(far_plane)) {
        return VD_INVALID;
    }
    if (!(depth > 0.0f) || !(near_plane > 0.0f) || !(far_plane > near_plane)) {
        return VD_INVALID;
    }
    float span = far_plane - near_plane;
    if (!(span > 0.0f) || !isfinite(span)) return VD_INVALID;
    float f_over = far_plane / span;
    if (!isfinite(f_over)) return VD_INVALID;

    float clip_z;
    if (depth_range == VD_DEPTH_OPENGL) {
        clip_z = depth * (2.0f * f_over - 1.0f) -
                 2.0f * near_plane * f_over;
    } else {
        clip_z = depth * f_over - near_plane * f_over;
    }
    if (!isfinite(clip_z)) return VD_INVALID;
    *out_clip_z = clip_z;
    return VD_OK;
}

vd_status vd_depth_to_clip_z(
    vd_depth_range depth_range,
    float depth,
    float near_plane,
    float far_plane,
    float *out_clip_z)
{
    if (out_clip_z == NULL) return VD_INVALID;
    *out_clip_z = 0.0f;
    return depth_to_clip_z_impl(depth_range, depth, near_plane, far_plane,
                                out_clip_z);
}

vd_status vd_depth_to_ndc_z(
    vd_depth_range depth_range,
    float depth,
    float near_plane,
    float far_plane,
    float *out_ndc_z)
{
    if (out_ndc_z == NULL) return VD_INVALID;
    *out_ndc_z = 0.0f;
    float clip_z;
    vd_status status = depth_to_clip_z_impl(
        depth_range, depth, near_plane, far_plane, &clip_z);
    if (status != VD_OK) return status;
    float ndc_z = clip_z / depth;
    if (!isfinite(ndc_z)) return VD_INVALID;
    *out_ndc_z = ndc_z;
    return VD_OK;
}

static vd_status project_clip_impl(
    const vd_projector *projector,
    float view_x,
    float view_y,
    float view_z,
    float near_plane,
    float far_plane,
    vd_depth_range depth_range,
    float out_clip_xyzw[4])
{
    out_clip_xyzw[0] = out_clip_xyzw[1] = out_clip_xyzw[2] = out_clip_xyzw[3] = 0.0f;
    if (projector == NULL) return VD_INVALID;
    if (!depth_range_valid(depth_range)) return VD_INVALID;
    if (!isfinite(view_x) || !isfinite(view_y) || !isfinite(view_z)) {
        return VD_INVALID;
    }
    if (!isfinite(near_plane) || !isfinite(far_plane)) return VD_INVALID;
    if (!(near_plane > 0.0f) || !(far_plane > near_plane)) return VD_INVALID;

    /* Rasterization callers must not project non-positive view depth, even
     * when a full-sphere lens can map the direction finitely. */
    float depth = -view_z;
    if (!(depth > 0.0f)) return VD_BEHIND;
    if (!isfinite(depth)) return VD_INVALID;

    float ndc_x, ndc_y;
    vd_status status = project_direction_impl(
        projector, view_x, view_y, view_z, &ndc_x, &ndc_y);
    if (status != VD_OK) return status;

    float clip_z;
    status = depth_to_clip_z_impl(
        depth_range, depth, near_plane, far_plane, &clip_z);
    if (status != VD_OK) return status;

    float clip_xyz[3] = { ndc_x * depth, ndc_y * depth, clip_z };
    if (!finite3(clip_xyz)) return VD_INVALID;

    out_clip_xyzw[0] = clip_xyz[0];
    out_clip_xyzw[1] = clip_xyz[1];
    out_clip_xyzw[2] = clip_xyz[2];
    out_clip_xyzw[3] = depth;
    return VD_OK;
}

vd_status vd_project_clip_range(
    const vd_projector *projector,
    float view_x,
    float view_y,
    float view_z,
    float near_plane,
    float far_plane,
    vd_depth_range depth_range,
    float out_clip_xyzw[4])
{
    if (out_clip_xyzw == NULL) return VD_INVALID;
    return project_clip_impl(projector, view_x, view_y, view_z,
                             near_plane, far_plane, depth_range,
                             out_clip_xyzw);
}

vd_status vd_project_clip_range_checked(
    const vd_projector *projector,
    float view_x,
    float view_y,
    float view_z,
    float near_plane,
    float far_plane,
    vd_depth_range depth_range,
    float out_clip_xyzw[4])
{
    if (out_clip_xyzw == NULL) return VD_INVALID;
    if (!projector_is_valid(projector)) {
        out_clip_xyzw[0] = out_clip_xyzw[1] = 0.0f;
        out_clip_xyzw[2] = out_clip_xyzw[3] = 0.0f;
        return VD_INVALID;
    }
    return project_clip_impl(projector, view_x, view_y, view_z,
                             near_plane, far_plane, depth_range,
                             out_clip_xyzw);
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
    return vd_project_clip_range(projector, view_x, view_y, view_z,
                                 near_plane, far_plane, VD_DEPTH_OPENGL,
                                 out_clip_xyzw);
}

vd_status vd_project_clip_checked(
    const vd_projector *projector,
    float view_x,
    float view_y,
    float view_z,
    float near_plane,
    float far_plane,
    float out_clip_xyzw[4])
{
    return vd_project_clip_range_checked(
        projector, view_x, view_y, view_z, near_plane, far_plane,
        VD_DEPTH_OPENGL, out_clip_xyzw);
}

static int direct_mapping_grid_safe(const vd_projector *projector)
{
    const int steps = VD_INTERNAL_DIRECT_GRID_STEPS;
    for (int iy = 0; iy <= steps; iy++) {
        float ndc_y = (float)iy / (float)steps * 2.0f - 1.0f;
        for (int ix = 0; ix <= steps; ix++) {
            float ndc_x = (float)ix / (float)steps * 2.0f - 1.0f;
            float ray[3];
            if (vd_screen_to_ray(projector, ndc_x, ndc_y, ray) != VD_OK) {
                return 0;
            }
            if (!(-ray[2] > VD_INTERNAL_DIRECT_MIN_FORWARD_Z)) return 0;

            float out_x, out_y;
            if (vd_project_direction(projector, ray[0], ray[1], ray[2],
                                     &out_x, &out_y) != VD_OK) {
                return 0;
            }
            if (!isfinite(out_x) || !isfinite(out_y)) return 0;
            if (fabsf(out_x - ndc_x) > VD_INTERNAL_DIRECT_ROUNDTRIP_TOL ||
                fabsf(out_y - ndc_y) > VD_INTERNAL_DIRECT_ROUNDTRIP_TOL) {
                return 0;
            }
        }
    }
    return 1;
}

static float projector_curvature_unchecked(const vd_projector *projector)
{
    float curvature_a = ops_for(projector->projection_a)->info.curvature;
    float curvature_b = ops_for(projector->projection_b)->info.curvature;
    if (projector->blend <= 0.0f) return curvature_a;
    if (projector->blend >= 1.0f) return curvature_b;
    return curvature_a + (curvature_b - curvature_a) * projector->blend;
}

static vd_direct_support classify_direct_support(const vd_projector *projector)
{
    if (!direct_mapping_grid_safe(projector)) return VD_DIRECT_NONE;
    if (projector_curvature_unchecked(projector) > 0.0f) {
        return VD_DIRECT_CONSTRAINED;
    }
    return VD_DIRECT_FULL;
}

vd_direct_support vd_projector_direct_support(const vd_projector *projector)
{
    if (!projector_is_valid(projector)) return VD_DIRECT_NONE;
    return projector->direct_support;
}
