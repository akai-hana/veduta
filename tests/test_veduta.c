/* SPDX-License-Identifier: MPL-2.0 */
#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "veduta.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int failures = 0;

static void check(int condition, const char *expr, const char *file, int line)
{
    if (!condition) {
        fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expr);
        failures++;
    }
}

static void check_near(double a, double b, double tol,
                       const char *a_expr, const char *b_expr,
                       const char *file, int line)
{
    if (!(fabs(a - b) <= tol)) {
        fprintf(stderr, "FAIL %s:%d: %s (%.9g) != %s (%.9g) tol %g\n",
                file, line, a_expr, a, b_expr, b, tol);
        failures++;
    }
}

#define CHECK(condition) check((condition) != 0, #condition, __FILE__, __LINE__)
#define CHECK_NEAR(a, b, tol) check_near((double)(a), (double)(b), (double)(tol), #a, #b, __FILE__, __LINE__)

static void check_zero3(const float v[3], const char *file, int line)
{
    check(v[0] == 0.0f && v[1] == 0.0f && v[2] == 0.0f,
          "ray is zeroed", file, line);
}

static void check_zero2(float x, float y, const char *file, int line)
{
    check(x == 0.0f && y == 0.0f, "NDC output is zeroed", file, line);
}

static void check_zero4(const float v[4], const char *file, int line)
{
    check(v[0] == 0.0f && v[1] == 0.0f && v[2] == 0.0f && v[3] == 0.0f,
          "clip output is zeroed", file, line);
}

#define CHECK_ZERO3(v) check_zero3((v), __FILE__, __LINE__)
#define CHECK_ZERO2(x, y) check_zero2((x), (y), __FILE__, __LINE__)
#define CHECK_ZERO4(v) check_zero4((v), __FILE__, __LINE__)

static int projector_all_finite(const vd_projector *p)
{
    if (!isfinite(p->blend) || !isfinite(p->hfov_deg) || !isfinite(p->aspect)) {
        return 0;
    }
    for (int i = 0; i < 4; i++) {
        if (!isfinite(p->scale[i])) return 0;
    }
    return 1;
}

static void test_info(void)
{
    const struct {
        const char *name;
        float max_hfov;
        float curvature;
        unsigned flags;
    } expected[] = {
        { "rectilinear", VD_PROJ_MAX_HFOV_RECTILINEAR, 0.0f, 0u },
        { "panini", VD_PROJ_MAX_HFOV_PANINI, 1.0f, VD_INFO_ANTIPODE },
        { "stereographic", VD_PROJ_MAX_HFOV_STEREOGRAPHIC, 1.5f,
          VD_INFO_ANTIPODE },
        { "mercator", VD_PROJ_MAX_HFOV_MERCATOR, 2.0f,
          VD_INFO_POLES | VD_INFO_SEAM },
        { "equirectangular", VD_PROJ_MAX_HFOV_EQUIRECTANGULAR, 2.0f,
          VD_INFO_POLES | VD_INFO_SEAM },
    };
    CHECK(VD_RECTILINEAR == VD_PROJ_RECTILINEAR);
    CHECK(VD_PANINI == VD_PROJ_PANINI);
    CHECK(VD_STEREOGRAPHIC == VD_PROJ_STEREOGRAPHIC);
    CHECK(VD_MERCATOR == VD_PROJ_MERCATOR);
    CHECK(VD_EQUIRECTANGULAR == VD_PROJ_EQUIRECTANGULAR);
    CHECK(VD_PROJECTION_COUNT == VD_PROJ_COUNT);
    for (int i = 0; i < VD_PROJECTION_COUNT; i++) {
        const vd_projection_info *info = vd_projection_info_get((vd_projection)i);
        CHECK(info != NULL);
        CHECK(info == vd_projection_info_get((vd_projection)i));
        CHECK(info->name != NULL && strcmp(info->name, expected[i].name) == 0);
        CHECK(info->max_hfov_deg == expected[i].max_hfov);
        CHECK(info->curvature == expected[i].curvature);
        CHECK(info->flags == expected[i].flags);
    }
    CHECK(vd_projection_info_get((vd_projection)99) ==
          vd_projection_info_get(VD_RECTILINEAR));
    CHECK(vd_projection_info_get((vd_projection)-1) ==
          vd_projection_info_get(VD_RECTILINEAR));
}

static void test_fov(void)
{
    CHECK_NEAR(vd_hfov_to_vfov(90.0f, 1.0f), 90.0, 1e-4);
    CHECK_NEAR(vd_vfov_to_hfov(90.0f, 1.0f), 90.0, 1e-4);
    const float aspect = 16.0f / 9.0f;
    float hfov = 100.0f;
    float vfov = vd_hfov_to_vfov(hfov, aspect);
    CHECK(vfov > 0.0f && vfov < hfov);
    CHECK_NEAR(vd_vfov_to_hfov(vfov, aspect), hfov, 1e-3);

    /* Inputs and outputs are clamped to the rectilinear helper range. */
    CHECK_NEAR(vd_hfov_to_vfov(0.0f, 1.0f), 1.0, 1e-4);
    CHECK_NEAR(vd_hfov_to_vfov(-50.0f, 1.0f), 1.0, 1e-4);
    CHECK_NEAR(vd_hfov_to_vfov(1000.0f, 1.0f), 178.0, 1e-4);
    CHECK_NEAR(vd_vfov_to_hfov(0.0f, 1.0f), 1.0, 1e-4);
    CHECK_NEAR(vd_vfov_to_hfov(1000.0f, 1.0f), 178.0, 1e-4);
    CHECK_NEAR(vd_hfov_to_vfov(NAN, 1.0f), 90.0, 1e-4);
    CHECK_NEAR(vd_hfov_to_vfov(INFINITY, 1.0f), 178.0, 1e-4);
    CHECK_NEAR(vd_vfov_to_hfov(NAN, 1.0f), 90.0, 1e-4);
    CHECK_NEAR(vd_vfov_to_hfov(-INFINITY, 1.0f), 1.0, 1e-4);

    /* Extreme/invalid aspect ratios stay finite and in range. */
    const float bad_aspects[] = { 0.0f, -1.0f, NAN, -INFINITY, INFINITY };
    for (size_t i = 0; i < sizeof(bad_aspects) / sizeof(bad_aspects[0]); i++) {
        float h = vd_hfov_to_vfov(90.0f, bad_aspects[i]);
        float v = vd_vfov_to_hfov(90.0f, bad_aspects[i]);
        CHECK(isfinite(h) && h >= 1.0f && h <= 178.0f);
        CHECK(isfinite(v) && v >= 1.0f && v <= 178.0f);
    }
}

static void test_projection_fov(void)
{
    const double deg_per_rad = 180.0 / M_PI;

    /* Rectilinear projection matches the legacy helpers in their shared range. */
    const float aspects[] = { 0.5f, 1.0f, 16.0f / 9.0f, 3.0f };
    const float rect_hfovs[] = { 30.0f, 60.0f, 90.0f, 120.0f, 150.0f };
    for (size_t i = 0; i < sizeof(rect_hfovs) / sizeof(rect_hfovs[0]); i++) {
        for (size_t j = 0; j < sizeof(aspects) / sizeof(aspects[0]); j++) {
            float hfov = rect_hfovs[i];
            float aspect = aspects[j];
            float vfov = vd_projection_hfov_to_vfov(VD_RECTILINEAR, hfov, aspect);
            CHECK_NEAR(vfov, vd_hfov_to_vfov(hfov, aspect), 1e-4);
            CHECK_NEAR(vd_projection_vfov_to_hfov(VD_RECTILINEAR, vfov, aspect),
                       vd_vfov_to_hfov(vfov, aspect), 1e-4);
            CHECK_NEAR(vd_projection_vfov_to_hfov(VD_RECTILINEAR, vfov, aspect),
                       hfov, 1e-3);
        }
    }

    /* Projection-specific formulas and non-unit-aspect behavior. */
    CHECK_NEAR(vd_projection_hfov_to_vfov(VD_RECTILINEAR, 90.0f, 1.0f), 90.0, 1e-4);
    CHECK_NEAR(vd_projection_hfov_to_vfov(VD_STEREOGRAPHIC, 90.0f, 1.0f), 90.0, 1e-4);
    CHECK_NEAR(vd_projection_hfov_to_vfov(VD_STEREOGRAPHIC, 120.0f, 1.0f), 120.0, 1e-4);
    CHECK_NEAR(vd_projection_hfov_to_vfov(VD_EQUIRECTANGULAR, 120.0f, 1.0f), 120.0, 1e-4);
    CHECK_NEAR(vd_projection_hfov_to_vfov(VD_PANINI, 90.0f, 1.0f),
               2.0 * atan(2.0 * tan(M_PI / 8.0)) * deg_per_rad, 1e-3);
    CHECK_NEAR(vd_projection_hfov_to_vfov(VD_MERCATOR, 360.0f, 1.0f),
               4.0 * atan(tanh(M_PI / 2.0)) * deg_per_rad, 1e-3);
    CHECK_NEAR(vd_projection_hfov_to_vfov(VD_EQUIRECTANGULAR, 360.0f, 1.0f), 180.0, 1e-4);
    CHECK_NEAR(vd_projection_hfov_to_vfov(VD_EQUIRECTANGULAR, 360.0f, 2.0f), 180.0, 1e-4);
    CHECK_NEAR(vd_projection_hfov_to_vfov(VD_EQUIRECTANGULAR, 360.0f, 4.0f), 90.0, 1e-4);
    CHECK_NEAR(vd_projection_vfov_to_hfov(VD_EQUIRECTANGULAR, 180.0f, 1.6f), 288.0, 1e-3);

    /* Roundtrips across projections and aspects away from saturation. */
    for (int p = 0; p < VD_PROJECTION_COUNT; p++) {
        vd_projection projection = (vd_projection)p;
        const vd_projection_info *info = vd_projection_info_get(projection);
        for (size_t i = 0; i < sizeof(aspects) / sizeof(aspects[0]); i++) {
            float aspect = aspects[i];
            float hfovs[] = { 30.0f, 60.0f, 100.0f };
            for (size_t j = 0; j < sizeof(hfovs) / sizeof(hfovs[0]); j++) {
                float hfov = hfovs[j];
                float vfov = vd_projection_hfov_to_vfov(projection, hfov, aspect);
                CHECK(isfinite(vfov) && vfov >= VD_MIN_VFOV_DEG && vfov <= VD_MAX_VFOV_DEG);
                if (projection == VD_EQUIRECTANGULAR && vfov >= 180.0f - 1e-4f) {
                    /* The display reaches past the poles; forward FOV saturates. */
                    continue;
                }
                float back = vd_projection_vfov_to_hfov(projection, vfov, aspect);
                CHECK(isfinite(back) && back >= VD_MIN_HFOV_DEG && back <= info->max_hfov_deg);
                CHECK_NEAR(back, hfov, 2e-3);
            }
        }
    }

    /* Unreachable vertical angles saturate to each projection's horizontal max. */
    CHECK_NEAR(vd_projection_vfov_to_hfov(VD_RECTILINEAR, 180.0f, 1.0f),
               vd_projection_info_get(VD_RECTILINEAR)->max_hfov_deg, 1e-4);
    CHECK_NEAR(vd_projection_vfov_to_hfov(VD_PANINI, 180.0f, 1.0f),
               vd_projection_info_get(VD_PANINI)->max_hfov_deg, 1e-4);
    CHECK_NEAR(vd_projection_vfov_to_hfov(VD_MERCATOR, 180.0f, 1.0f),
               vd_projection_info_get(VD_MERCATOR)->max_hfov_deg, 1e-4);
    CHECK_NEAR(vd_projection_vfov_to_hfov(VD_STEREOGRAPHIC, 360.0f, 1.0f),
               vd_projection_info_get(VD_STEREOGRAPHIC)->max_hfov_deg, 1e-4);
    CHECK_NEAR(vd_projection_vfov_to_hfov(VD_EQUIRECTANGULAR, 200.0f, 1.0f),
               vd_projection_info_get(VD_EQUIRECTANGULAR)->max_hfov_deg, 1e-4);
    CHECK_NEAR(vd_projection_vfov_to_hfov(VD_STEREOGRAPHIC, 270.0f, 1.0f), 270.0, 1e-3);

    /* Exact earlier saturation points depend on aspect ratio. */
    const double wide = 16.0 / 9.0;
    const double merc_threshold = 4.0 * atan(tanh(M_PI / (2.0 * wide))) *
                                  deg_per_rad;
    CHECK_NEAR(vd_projection_vfov_to_hfov(VD_MERCATOR,
               (float)(merc_threshold - 4.0), (float)wide) < 360.0, 1, 1e-4);
    CHECK_NEAR(vd_projection_vfov_to_hfov(VD_MERCATOR,
               (float)(merc_threshold + 0.5), (float)wide), 360.0, 1e-4);

    const double panini_threshold = 2.0 * atan(
        2.0 * tan(89.5 * M_PI / 180.0) / wide) * deg_per_rad;
    CHECK(vd_projection_vfov_to_hfov(VD_PANINI,
          (float)(panini_threshold - 2.0), (float)wide) < 358.0f);
    CHECK_NEAR(vd_projection_vfov_to_hfov(VD_PANINI,
               (float)(panini_threshold + 0.5), (float)wide), 358.0, 1e-3);

    const double rect_threshold = 2.0 * atan(
        tan(89.0 * M_PI / 180.0) / wide) * deg_per_rad;
    CHECK(vd_projection_vfov_to_hfov(VD_RECTILINEAR,
          (float)(rect_threshold - 1.0), (float)wide) < 178.0f);
    CHECK_NEAR(vd_projection_vfov_to_hfov(VD_RECTILINEAR,
               (float)(rect_threshold + 0.5), (float)wide), 178.0, 1e-3);

    const double stereo_threshold = 4.0 * atan(
        tan(89.5 * M_PI / 180.0) / wide) * deg_per_rad;
    CHECK(vd_projection_vfov_to_hfov(VD_STEREOGRAPHIC,
          (float)(stereo_threshold - 2.0), (float)wide) < 358.0f);
    CHECK_NEAR(vd_projection_vfov_to_hfov(VD_STEREOGRAPHIC,
               (float)(stereo_threshold + 0.5), (float)wide), 358.0, 1e-3);

    CHECK_NEAR(vd_projection_vfov_to_hfov(VD_EQUIRECTANGULAR, 90.0f, 4.0f),
               360.0, 1e-3);
    CHECK_NEAR(vd_projection_vfov_to_hfov(VD_EQUIRECTANGULAR, 90.0f, 2.0f),
               180.0, 1e-3);

    /* Horizontal FOV saturates at each projection's maximum. */
    const float aspects_for_sat[] = { 0.5f, 1.0f, 16.0f / 9.0f, 3.0f };
    for (int p = 0; p < VD_PROJECTION_COUNT; p++) {
        const vd_projection_info *info = vd_projection_info_get((vd_projection)p);
        for (size_t i = 0; i < sizeof(aspects_for_sat) /
             sizeof(aspects_for_sat[0]); i++) {
            CHECK(vd_projection_hfov_to_vfov((vd_projection)p,
                  info->max_hfov_deg + 20.0f, aspects_for_sat[i]) ==
                  vd_projection_hfov_to_vfov((vd_projection)p,
                  info->max_hfov_deg, aspects_for_sat[i]));
        }
    }

    /* Sanitization, clamping, finite/positive guarantees, and fallback. */
    const float bad_aspects[] = { 0.0f, -1.0f, NAN, -INFINITY, INFINITY };
    for (int p = 0; p < VD_PROJECTION_COUNT; p++) {
        vd_projection projection = (vd_projection)p;
        const vd_projection_info *info = vd_projection_info_get(projection);
        CHECK(vd_projection_hfov_to_vfov(projection, NAN, 1.6f) ==
              vd_projection_hfov_to_vfov(projection, 90.0f, 1.6f));
        CHECK(vd_projection_vfov_to_hfov(projection, NAN, 1.6f) ==
              vd_projection_vfov_to_hfov(projection, 90.0f, 1.6f));
        CHECK(vd_projection_hfov_to_vfov(projection, 0.0f, 1.6f) ==
              vd_projection_hfov_to_vfov(projection, -50.0f, 1.6f));
        CHECK(vd_projection_hfov_to_vfov(projection, INFINITY, 1.6f) ==
              vd_projection_hfov_to_vfov(projection, VD_MAX_HFOV_DEG, 1.6f));
        CHECK(vd_projection_vfov_to_hfov(projection, INFINITY, 1.6f) == info->max_hfov_deg);
        for (size_t i = 0; i < sizeof(bad_aspects) / sizeof(bad_aspects[0]); i++) {
            float v = vd_projection_hfov_to_vfov(projection, 90.0f, bad_aspects[i]);
            float h = vd_projection_vfov_to_hfov(projection, 90.0f, bad_aspects[i]);
            CHECK(isfinite(v) && v >= VD_MIN_VFOV_DEG && v <= VD_MAX_VFOV_DEG);
            CHECK(isfinite(h) && h >= VD_MIN_HFOV_DEG && h <= info->max_hfov_deg);
        }
        for (int f = -90; f <= 720; f += 90) {
            float h = vd_projection_vfov_to_hfov(projection, (float)f, 1.6f);
            CHECK(isfinite(h) && h >= VD_MIN_HFOV_DEG && h <= info->max_hfov_deg);
        }
    }
    CHECK(vd_projection_hfov_to_vfov((vd_projection)99, 100.0f, 1.6f) ==
          vd_projection_hfov_to_vfov(VD_RECTILINEAR, 100.0f, 1.6f));
    CHECK(vd_projection_vfov_to_hfov((vd_projection)-1, 70.0f, 1.6f) ==
          vd_projection_vfov_to_hfov(VD_RECTILINEAR, 70.0f, 1.6f));
}

static void test_scales(void)
{
    CHECK_NEAR(vd_projection_scale(VD_RECTILINEAR, 90.0f), tanf((float)(M_PI / 4.0)), 1e-5);
    CHECK_NEAR(vd_projection_scale(VD_PANINI, 180.0f), 2.0, 1e-5);
    CHECK_NEAR(vd_projection_scale(VD_STEREOGRAPHIC, 180.0f), 1.0, 1e-5);
    CHECK_NEAR(vd_projection_scale(VD_MERCATOR, 180.0f), (float)(M_PI / 2.0), 1e-5);
    CHECK_NEAR(vd_projection_scale(VD_EQUIRECTANGULAR, 180.0f), (float)(M_PI / 2.0), 1e-5);

    /* Scales stay finite and positive at extreme field of view. */
    for (int i = 0; i < VD_PROJECTION_COUNT; i++) {
        for (int f = -90; f <= 720; f += 30) {
            float scale = vd_projection_scale((vd_projection)i, (float)f);
            CHECK(isfinite(scale) && scale > 0.0f);
        }
    }
    for (int i = 0; i < VD_PROJECTION_COUNT; i++) {
        float min_scale = vd_projection_scale((vd_projection)i, VD_MIN_HFOV_DEG);
        CHECK(vd_projection_scale((vd_projection)i, 0.0f) == min_scale);
        CHECK(vd_projection_scale((vd_projection)i, -30.0f) == min_scale);
        CHECK(vd_projection_scale((vd_projection)i, NAN) ==
              vd_projection_scale((vd_projection)i, 90.0f));
        float max_scale = vd_projection_scale(
            (vd_projection)i, vd_projection_info_get((vd_projection)i)->max_hfov_deg);
        CHECK(vd_projection_scale((vd_projection)i, 1000.0f) == max_scale);
        CHECK(vd_projection_scale((vd_projection)i, INFINITY) == max_scale);
    }
    CHECK(vd_projection_scale((vd_projection)99, 90.0f) ==
          vd_projection_scale(VD_RECTILINEAR, 90.0f));
}

static void test_sanitization(void)
{
    vd_projector nan_p = vd_projector_create(
        (vd_projection)99, (vd_projection)-7, NAN, NAN, NAN);
    CHECK(nan_p.projection_a == VD_RECTILINEAR);
    CHECK(nan_p.projection_b == VD_RECTILINEAR);
    CHECK(nan_p.blend == 0.0f);
    CHECK(nan_p.hfov_deg == 90.0f);
    CHECK(nan_p.aspect == VD_MIN_ASPECT);
    CHECK(projector_all_finite(&nan_p));

    vd_projector clamp_low = vd_projector_create(
        VD_PANINI, VD_MERCATOR, -INFINITY, -20.0f, -4.0f);
    CHECK(clamp_low.blend == 0.0f);
    CHECK(clamp_low.hfov_deg == VD_MIN_HFOV_DEG);
    CHECK(clamp_low.aspect == VD_MIN_ASPECT);
    CHECK(projector_all_finite(&clamp_low));

    vd_projector clamp_high = vd_projector_create(
        VD_PANINI, VD_MERCATOR, INFINITY, INFINITY, INFINITY);
    CHECK(clamp_high.blend == 1.0f);
    CHECK(clamp_high.hfov_deg == VD_MAX_HFOV_DEG);
    CHECK(clamp_high.aspect == VD_MAX_ASPECT);
    CHECK(projector_all_finite(&clamp_high));

    vd_projector auto_nan = vd_projector_auto(NAN, NAN);
    CHECK(auto_nan.projection_a == VD_RECTILINEAR);
    CHECK(auto_nan.projection_b == VD_PANINI);
    CHECK(auto_nan.blend == 0.0f);
    CHECK(auto_nan.hfov_deg == 90.0f);
    CHECK(auto_nan.aspect == VD_MIN_ASPECT);
    CHECK(projector_all_finite(&auto_nan));

    vd_projector auto_inf = vd_projector_auto(INFINITY, INFINITY);
    CHECK(auto_inf.projection_a == VD_MERCATOR);
    CHECK(auto_inf.projection_b == VD_MERCATOR);
    CHECK(auto_inf.hfov_deg == VD_MAX_HFOV_DEG);
    CHECK(auto_inf.aspect == VD_MAX_ASPECT);
    CHECK(projector_all_finite(&auto_inf));

    /* Invalid lens modes fall back to plain OFF/rectilinear. */
    vd_lens_config lens = {
        (vd_lens_mode)99, 100.0f, VD_MERCATOR, VD_PANINI, 0.75f
    };
    vd_projector invalid_mode = vd_projector_init(&lens, 1.5f);
    CHECK(invalid_mode.projection_a == VD_RECTILINEAR);
    CHECK(invalid_mode.projection_b == VD_RECTILINEAR);
    CHECK(invalid_mode.blend == 0.0f);
    CHECK(invalid_mode.hfov_deg == 100.0f);
    CHECK(invalid_mode.aspect == 1.5f);
    CHECK(projector_all_finite(&invalid_mode));

    lens.mode = VD_LENS_MANUAL;
    lens.fov_deg = NAN;
    lens.blend = NAN;
    vd_projector manual_nan = vd_projector_init(&lens, NAN);
    CHECK(manual_nan.hfov_deg == 90.0f);
    CHECK(manual_nan.blend == 1.0f);
    CHECK(manual_nan.aspect == VD_MIN_ASPECT);
    CHECK(manual_nan.projection_a == VD_PANINI);
    CHECK(manual_nan.projection_b == VD_MERCATOR);
    CHECK(projector_all_finite(&manual_nan));
    CHECK(vd_projector_validate(&manual_nan) == VD_OK);
}

static void expect_malformed_projector(vd_projector p);
static void check_zero_uniforms(const vd_projection_uniforms *u,
                                const char *file, int line);

static void test_authoritative_state(void)
{
    vd_projector base = vd_projector_create(
        VD_PANINI, VD_MERCATOR, 0.5f, 140.0f, 1.6f);
    CHECK(vd_projector_validate(&base) == VD_OK);

    /* Reversed construction is canonicalized without changing the mapping. */
    vd_projector reversed = vd_projector_create(
        VD_MERCATOR, VD_PANINI, 0.5f, 140.0f, 1.6f);
    vd_projector expected = vd_projector_create(
        VD_PANINI, VD_MERCATOR, 0.5f, 140.0f, 1.6f);
    CHECK(vd_projector_validate(&reversed) == VD_OK);
    CHECK(reversed.projection_a == expected.projection_a);
    CHECK(reversed.projection_b == expected.projection_b);
    CHECK(reversed.blend == expected.blend);
    CHECK(reversed.hfov_deg == expected.hfov_deg);
    CHECK(reversed.aspect == expected.aspect);
    for (int i = 0; i < 4; i++) CHECK(reversed.scale[i] == expected.scale[i]);

    vd_projector asym = vd_projector_create(
        VD_MERCATOR, VD_PANINI, 0.25f, 140.0f, 1.6f);
    CHECK(asym.projection_a == VD_PANINI);
    CHECK(asym.projection_b == VD_MERCATOR);
    CHECK_NEAR(asym.blend, 0.75, 1e-7);
    CHECK(vd_projector_validate(&asym) == VD_OK);

    /* Every constructor result validates and exposes the exact snapshot. */
    vd_projection_uniforms u;
    CHECK(vd_projector_uniforms(&base, &u) == 1);
    CHECK(u.aspect == base.aspect);
    CHECK(u.scale[0] == base.scale[0] && u.scale[1] == base.scale[1]);
    CHECK(u.scale[2] == base.scale[2] && u.scale[3] == base.scale[3]);
    CHECK(u.projection_a == (int)base.projection_a);
    CHECK(u.projection_b == (int)base.projection_b);
    CHECK(u.blend == base.blend);
    CHECK(u.hfov_deg == base.hfov_deg);

    /* Reconfiguration is the only supported mutator and sanitizes atomically. */
    vd_projector target = base;
    vd_lens_config lens = {
        VD_LENS_MANUAL, 110.0f, VD_EQUIRECTANGULAR, VD_RECTILINEAR, 0.25f
    };
    CHECK(vd_projector_reconfigure(&target, &lens, 2.0f) == VD_OK);
    CHECK(vd_projector_validate(&target) == VD_OK);
    CHECK(target.projection_a == VD_RECTILINEAR);
    CHECK(target.projection_b == VD_EQUIRECTANGULAR);
    CHECK_NEAR(target.blend, 0.75, 1e-7);
    CHECK_NEAR(target.hfov_deg, 110.0, 1e-6);
    CHECK_NEAR(target.aspect, 2.0, 1e-6);

    vd_lens_config bad_lens = {
        VD_LENS_AUTO, NAN, (vd_projection)99, (vd_projection)-4, NAN
    };
    CHECK(vd_projector_reconfigure(&target, &bad_lens, NAN) == VD_OK);
    CHECK(vd_projector_validate(&target) == VD_OK);
    CHECK(target.hfov_deg == 90.0f);
    CHECK(target.aspect == VD_MIN_ASPECT);

    vd_projector saved = target;
    CHECK(vd_projector_reconfigure(NULL, &lens, 1.0f) == VD_INVALID);
    vd_projector *null_projector = NULL;
    CHECK(vd_projector_reconfigure(null_projector, &lens, 1.0f) == VD_INVALID);
    CHECK(memcmp(&saved, &target, sizeof(target)) == 0);

    /* Inconsistent derived scales are rejected consistently everywhere. */
    vd_projector drift = base;
    drift.scale[3] = drift.scale[3] * 1.01f + 0.001f;
    expect_malformed_projector(drift);
}

static void check_zero_uniforms(const vd_projection_uniforms *u,
                                const char *file, int line)
{
    check(u->aspect == 0.0f &&
          u->scale[0] == 0.0f && u->scale[1] == 0.0f &&
          u->scale[2] == 0.0f && u->scale[3] == 0.0f &&
          u->projection_a == 0 && u->projection_b == 0 &&
          u->blend == 0.0f && u->hfov_deg == 0.0f,
          "uniform snapshot is zeroed", file, line);
}

static void expect_malformed_projector(vd_projector p)
{
    CHECK(vd_projector_validate(&p) == VD_INVALID);
    float ray[3] = { 1.0f, 2.0f, 3.0f };
    CHECK(vd_screen_to_ray(&p, 0.0f, 0.0f, ray) == VD_INVALID);
    CHECK_ZERO3(ray);

    float x = 9.0f, y = 9.0f;
    CHECK(vd_project_direction(&p, 0.0f, 0.0f, -1.0f, &x, &y) == VD_INVALID);
    CHECK_ZERO2(x, y);

    float clip[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
    CHECK(vd_project_clip(&p, 0.0f, 0.0f, -1.0f, 0.1f, 100.0f, clip) == VD_INVALID);
    CHECK_ZERO4(clip);

    vd_projection_uniforms u = {
        1.0f, { 1.0f, 2.0f, 3.0f, 4.0f }, 1, 2, 0.5f, 100.0f
    };
    CHECK(vd_projector_uniforms(&p, &u) == 0);
    check_zero_uniforms(&u, __FILE__, __LINE__);

    CHECK(vd_projector_curvature(&p) == 0.0f);
    CHECK(vd_projector_direct_support(&p) == VD_DIRECT_NONE);
    CHECK(vd_projector_direct_supported(&p) == 0);
    CHECK(vd_projector_direct_mapping_supported(&p) == 0);
}

static void test_malformed_projector(void)
{
    const vd_projector base = vd_projector_create(
        VD_PANINI, VD_MERCATOR, 0.5f, 140.0f, 1.6f);
    vd_projector p;

    p = base; p.projection_a = (vd_projection)-1; expect_malformed_projector(p);
    p = base; p.projection_b = (vd_projection)VD_PROJECTION_COUNT; expect_malformed_projector(p);
    p = base; p.blend = -0.01f; expect_malformed_projector(p);
    p = base; p.blend = 1.01f; expect_malformed_projector(p);
    p = base; p.blend = NAN; expect_malformed_projector(p);
    p = base; p.blend = INFINITY; expect_malformed_projector(p);
    p = base; p.hfov_deg = 0.5f; expect_malformed_projector(p);
    p = base; p.hfov_deg = 361.0f; expect_malformed_projector(p);
    p = base; p.hfov_deg = NAN; expect_malformed_projector(p);
    p = base; p.hfov_deg = INFINITY; expect_malformed_projector(p);
    p = base; p.aspect = 0.0005f; expect_malformed_projector(p);
    p = base; p.aspect = 1001.0f; expect_malformed_projector(p);
    p = base; p.aspect = NAN; expect_malformed_projector(p);
    p = base; p.aspect = INFINITY; expect_malformed_projector(p);
    for (int i = 0; i < 4; i++) {
        p = base; p.scale[i] = 0.0f; expect_malformed_projector(p);
        p = base; p.scale[i] = -1.0f; expect_malformed_projector(p);
        p = base; p.scale[i] = 5e-7f; expect_malformed_projector(p);
        p = base; p.scale[i] = NAN; expect_malformed_projector(p);
        p = base; p.scale[i] = INFINITY; expect_malformed_projector(p);
        p = base; p.scale[i] = p.scale[i] + 0.25f;
        expect_malformed_projector(p);
    }
    /* Descending canonical pairs are rejected even if scales are intact. */
    p = base;
    {
        vd_projection swap = p.projection_a;
        p.projection_a = p.projection_b;
        p.projection_b = swap;
    }
    expect_malformed_projector(p);

    CHECK(vd_projector_validate(NULL) == VD_INVALID);
    CHECK(vd_projector_validate(&base) == VD_OK);
    vd_projection_uniforms u;
    CHECK(vd_projector_uniforms(NULL, &u) == 0);
    check_zero_uniforms(&u, __FILE__, __LINE__);
    CHECK(vd_projector_uniforms(&base, NULL) == 0);

    /* Malformed rectilinear projectors must not pass the direct check. */
    vd_projector rect = vd_projector_create(
        VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, 70.0f, 1.6f);
    CHECK(vd_projector_direct_supported(&rect) == 1);
    rect.aspect = NAN;
    CHECK(vd_projector_direct_supported(&rect) == 0);
    rect = vd_projector_create(VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, 70.0f, 1.6f);
    rect.scale[0] = NAN;
    CHECK(vd_projector_direct_supported(&rect) == 0);
}

static void check_roundtrip(vd_projector p, float ndc_x, float ndc_y, float tol)
{
    float ray[3];
    vd_status state = vd_screen_to_ray(&p, ndc_x, ndc_y, ray);
    CHECK(state == VD_OK);
    if (state != VD_OK) return;
    CHECK(isfinite(ray[0]) && isfinite(ray[1]) && isfinite(ray[2]));
    CHECK_NEAR(ray[0] * ray[0] + ray[1] * ray[1] + ray[2] * ray[2], 1.0, 1e-4);

    float out_x = 0.0f, out_y = 0.0f;
    state = vd_project_direction(&p, ray[0], ray[1], ray[2], &out_x, &out_y);
    CHECK(state == VD_OK);
    if (state != VD_OK) return;
    CHECK_NEAR(out_x, ndc_x, tol);
    CHECK_NEAR(out_y, ndc_y, tol);
}

static void test_roundtrips(void)
{
    const float aspect = 16.0f / 9.0f;
    const float points[][2] = {
        { 0.0f, 0.0f },
        { 0.3f, -0.2f },
        { -0.8f, 0.5f },
        { 1.0f, 1.0f },
        { -1.0f, -1.0f },
    };
    for (int proj = 0; proj < VD_PROJECTION_COUNT; proj++) {
        vd_projector p = vd_projector_create(
            (vd_projection)proj, (vd_projection)proj, 0.0f, 120.0f, aspect);
        for (size_t i = 0; i < sizeof(points) / sizeof(points[0]); i++) {
            check_roundtrip(p, points[i][0], points[i][1], 2e-3f);
        }
    }

    /* Blended projections use the Newton forward solve. */
    const struct {
        vd_projection a;
        vd_projection b;
        float blend;
        float hfov;
    } blends[] = {
        { VD_RECTILINEAR, VD_PANINI, 0.5f, 100.0f },
        { VD_RECTILINEAR, VD_PANINI, 0.75f, 120.0f },
        { VD_PANINI, VD_MERCATOR, 0.5f, 140.0f },
        { VD_RECTILINEAR, VD_STEREOGRAPHIC, 0.4f, 100.0f },
        { VD_STEREOGRAPHIC, VD_EQUIRECTANGULAR, 0.6f, 90.0f },
        { VD_MERCATOR, VD_EQUIRECTANGULAR, 0.5f, 80.0f },
    };
    const float blend_points[][2] = {
        { 0.0f, 0.0f },
        { 0.5f, 0.3f },
        { -0.6f, -0.25f },
        { 0.85f, -0.7f },
    };
    for (size_t i = 0; i < sizeof(blends) / sizeof(blends[0]); i++) {
        vd_projector p = vd_projector_create(
            blends[i].a, blends[i].b, blends[i].blend, blends[i].hfov, aspect);
        for (size_t j = 0; j < sizeof(blend_points) / sizeof(blend_points[0]); j++) {
            check_roundtrip(p, blend_points[j][0], blend_points[j][1], 2e-3f);
        }
    }

    /* A blend endpoint uses only its active projection, even when the other
     * projection's domain does not cover the sample. */
    vd_projector endpoint = vd_projector_create(
        VD_EQUIRECTANGULAR, VD_RECTILINEAR, 1.0f, 90.0f, 0.001f);
    check_roundtrip(endpoint, 0.0f, 0.5f, 2e-3f);
}

static void test_blend_contract(void)
{
    const float aspect = 16.0f / 9.0f;
    const struct {
        vd_projection a;
        vd_projection b;
        float blend;
        float hfov;
        float aspect;
    } cases[] = {
        { VD_RECTILINEAR, VD_PANINI, 0.25f, 100.0f, aspect },
        { VD_RECTILINEAR, VD_PANINI, 0.5f, 140.0f, aspect },
        { VD_PANINI, VD_MERCATOR, 0.5f, 140.0f, aspect },
        { VD_PANINI, VD_MERCATOR, 0.75f, 200.0f, 1.0f },
        { VD_RECTILINEAR, VD_EQUIRECTANGULAR, 0.5f, 90.0f, 1.5f },
        { VD_STEREOGRAPHIC, VD_EQUIRECTANGULAR, 0.6f, 90.0f, 1.0f },
        { VD_MERCATOR, VD_EQUIRECTANGULAR, 0.5f, 80.0f, 1.0f },
        { VD_STEREOGRAPHIC, VD_MERCATOR, 0.4f, 100.0f, aspect },
        { VD_RECTILINEAR, VD_MERCATOR, 0.6f, 100.0f, aspect },
    };
    const float points[][2] = {
        { 0.0f, 0.0f }, { 0.25f, -0.35f }, { -0.6f, 0.4f },
        { 0.8f, 0.2f }, { -0.15f, -0.75f },
    };

    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
        vd_projector ab = vd_projector_create(cases[c].a, cases[c].b,
            cases[c].blend, cases[c].hfov, cases[c].aspect);
        vd_projector ba = vd_projector_create(cases[c].b, cases[c].a,
            1.0f - cases[c].blend, cases[c].hfov, cases[c].aspect);
        CHECK(vd_projector_validate(&ab) == VD_OK);
        CHECK(vd_projector_validate(&ba) == VD_OK);
        CHECK(ab.projection_a == ba.projection_a);
        CHECK(ab.projection_b == ba.projection_b);
        CHECK_NEAR(ab.blend, ba.blend, 1e-7);
        CHECK(ab.hfov_deg == ba.hfov_deg);
        CHECK(ab.aspect == ba.aspect);
        for (int s = 0; s < 4; s++) CHECK_NEAR(ab.scale[s], ba.scale[s], 1e-6);
        CHECK(vd_projector_curvature(&ab) == vd_projector_curvature(&ba));

        for (size_t i = 0; i < sizeof(points) / sizeof(points[0]); i++) {
            float ray_ab[3], ray_ba[3];
            CHECK(vd_screen_to_ray(&ab, points[i][0], points[i][1], ray_ab) ==
                  vd_screen_to_ray(&ba, points[i][0], points[i][1], ray_ba));
            for (int k = 0; k < 3; k++) {
                CHECK_NEAR(ray_ab[k], ray_ba[k], 1e-6);
            }
            float x_ab = 0.0f, y_ab = 0.0f, x_ba = 0.0f, y_ba = 0.0f;
            vd_status s_ab = vd_project_direction(&ab, ray_ab[0], ray_ab[1],
                ray_ab[2], &x_ab, &y_ab);
            vd_status s_ba = vd_project_direction(&ba, ray_ab[0], ray_ab[1],
                ray_ab[2], &x_ba, &y_ba);
            CHECK(s_ab == s_ba);
            CHECK_NEAR(x_ab, x_ba, 2e-3);
            CHECK_NEAR(y_ab, y_ba, 2e-3);
        }
    }

    /* Endpoint blends are identical to the active pure projection. */
    vd_projector endpoint_a = vd_projector_create(
        VD_PANINI, VD_EQUIRECTANGULAR, 0.0f, 140.0f, 1.2f);
    vd_projector endpoint_b = vd_projector_create(
        VD_EQUIRECTANGULAR, VD_PANINI, 1.0f, 140.0f, 1.2f);
    CHECK(endpoint_a.projection_a == endpoint_b.projection_a);
    CHECK(endpoint_a.projection_b == endpoint_b.projection_b);
    CHECK(endpoint_a.blend == endpoint_b.blend);
    /* blend=1 with swapped order maps to pure Panini (canonical blend 0). */
    CHECK(endpoint_a.projection_a == VD_PANINI);
    CHECK(endpoint_a.blend == 0.0f);
    for (size_t i = 0; i < sizeof(points) / sizeof(points[0]); i++) {
        float ra[3], rb[3];
        CHECK(vd_screen_to_ray(&endpoint_a, points[i][0], points[i][1], ra) ==
              vd_screen_to_ray(&endpoint_b, points[i][0], points[i][1], rb));
        for (int k = 0; k < 3; k++) CHECK_NEAR(ra[k], rb[k], 1e-6);
    }

    /* Forward coordinate is monotonic in blend weight along the horizon. */
    vd_projector mono[9];
    for (int i = 0; i <= 8; i++) {
        mono[i] = vd_projector_create(VD_RECTILINEAR, VD_PANINI,
            (float)i / 8.0f, 100.0f, aspect);
    }
    const double theta = 30.0 * M_PI / 180.0;
    const float dir[3] = { (float)sin(theta), 0.0f, (float)-cos(theta) };
    float previous = -1.0e30f;
    for (int i = 0; i <= 8; i++) {
        float x = 0.0f, y = 0.0f;
        CHECK(vd_project_direction(&mono[i], dir[0], dir[1], dir[2],
              &x, &y) == VD_OK);
        CHECK(x >= previous - 1e-4f);
        CHECK_NEAR(y, 0.0, 1e-4);
        previous = x;
    }

    /* Round-trip grid across mixed, wide, and opposite projection pairs. */
    const struct {
        vd_projection a;
        vd_projection b;
        float blend;
        float hfov;
        float aspect;
    } grids[] = {
        { VD_RECTILINEAR, VD_EQUIRECTANGULAR, 0.5f, 90.0f, 1.5f },
        { VD_PANINI, VD_EQUIRECTANGULAR, 0.5f, 120.0f, 1.2f },
        { VD_STEREOGRAPHIC, VD_MERCATOR, 0.5f, 100.0f, aspect },
        { VD_RECTILINEAR, VD_MERCATOR, 0.5f, 200.0f, aspect },
        { VD_MERCATOR, VD_EQUIRECTANGULAR, 0.5f, 80.0f, 1.0f },
        { VD_PANINI, VD_EQUIRECTANGULAR, 0.5f, 300.0f, 1.0f },
    };
    for (size_t g = 0; g < sizeof(grids) / sizeof(grids[0]); g++) {
        vd_projector p = vd_projector_create(grids[g].a, grids[g].b,
            grids[g].blend, grids[g].hfov, grids[g].aspect);
        int ok_count = 0;
        for (int iy = -3; iy <= 3; iy++) {
            for (int ix = -3; ix <= 3; ix++) {
                float nx = (float)ix * 0.25f;
                float ny = (float)iy * 0.25f;
                float ray[3];
                vd_status rs = vd_screen_to_ray(&p, nx, ny, ray);
                if (rs != VD_OK) {
                    CHECK_ZERO3(ray);
                    continue;
                }
                float ox = 9.0f, oy = 9.0f;
                vd_status fs = vd_project_direction(&p, ray[0], ray[1], ray[2],
                    &ox, &oy);
                if (fs != VD_OK) {
                    CHECK_ZERO2(ox, oy);
                    continue;
                }
                CHECK(isfinite(ox) && isfinite(oy));
                CHECK_NEAR(ox, nx, 4e-3);
                CHECK_NEAR(oy, ny, 4e-3);
                ok_count++;
            }
        }
        CHECK(ok_count > 0);
    }

    /* Seams, poles, singularities, and convergence failures stay clean. */
    vd_projector eq = vd_projector_create(
        VD_MERCATOR, VD_EQUIRECTANGULAR, 0.5f, 120.0f, 1.5f);
    const float seam_pole_dirs[][3] = {
        { 0.0f, 1.0f, 0.0f }, { 0.0f, -1.0f, 0.0f },
        { 0.0f, 0.0f, -1.0f }, { 0.0f, 0.0f, 1.0f },
        { 1.0f, 0.0f, 0.0f }, { -1.0f, 0.0f, 0.0f },
        { 1.0f, 0.0001f, 1.0f }, { -1.0f, -0.0001f, 1.0f },
    };
    for (size_t i = 0; i < sizeof(seam_pole_dirs) / sizeof(seam_pole_dirs[0]); i++) {
        float x = 7.0f, y = 7.0f;
        vd_status s = vd_project_direction(&eq,
            seam_pole_dirs[i][0], seam_pole_dirs[i][1], seam_pole_dirs[i][2],
            &x, &y);
        if (s == VD_OK) {
            CHECK(isfinite(x) && isfinite(y));
        } else {
            CHECK(s == VD_INVALID || s == VD_BEHIND);
            CHECK_ZERO2(x, y);
        }
    }
    float ray[3] = { 1.0f, 2.0f, 3.0f };
    CHECK(vd_screen_to_ray(&eq, 0.0f, 4.0f, ray) == VD_INVALID);
    CHECK_ZERO3(ray);

    vd_projector convergence = vd_projector_create(
        VD_RECTILINEAR, VD_PANINI, 0.5f, 100.0f, aspect);
    float cx = 5.0f, cy = 5.0f;
    CHECK(vd_project_direction(&convergence, 0.0f, 0.0f, 1.0f, &cx, &cy) ==
          VD_INVALID);
    CHECK_ZERO2(cx, cy);

    vd_projector tiny_domain = vd_projector_create(
        VD_RECTILINEAR, VD_EQUIRECTANGULAR, 0.5f, 360.0f, 1.0f);
    ray[0] = ray[1] = ray[2] = 4.0f;
    CHECK(vd_screen_to_ray(&tiny_domain, 0.0f, 1.5f, ray) == VD_INVALID);
    CHECK_ZERO3(ray);
}

static void test_domains_and_overflow(void)
{
    const float aspect = 16.0f / 9.0f;
    for (int proj = 0; proj < VD_PROJECTION_COUNT; proj++) {
        vd_projector p = vd_projector_create(
            (vd_projection)proj, (vd_projection)proj, 0.0f, 100.0f, aspect);
        const float bad_ndc[][2] = {
            { NAN, 0.0f }, { 0.0f, NAN }, { INFINITY, 0.0f },
            { 0.0f, -INFINITY },
        };
        for (size_t i = 0; i < sizeof(bad_ndc) / sizeof(bad_ndc[0]); i++) {
            float ray[3] = { 1.0f, 2.0f, 3.0f };
            CHECK(vd_screen_to_ray(&p, bad_ndc[i][0], bad_ndc[i][1], ray) == VD_INVALID);
            CHECK_ZERO3(ray);
        }
    }

    /* Unnormalized inverse math must fail cleanly instead of overflowing. */
    vd_projector merc = vd_projector_create(
        VD_MERCATOR, VD_MERCATOR, 0.0f, 360.0f, 0.001f);
    float ray[3] = { 1.0f, 2.0f, 3.0f };
    CHECK(vd_screen_to_ray(&merc, 0.0f, 1.0f, ray) == VD_INVALID);
    CHECK_ZERO3(ray);

    const float huge = 1e30f;
    for (int proj = 0; proj < VD_PROJECTION_COUNT; proj++) {
        vd_projector p = vd_projector_create(
            (vd_projection)proj, (vd_projection)proj, 0.0f, 100.0f, 1.0f);
        ray[0] = ray[1] = ray[2] = 7.0f;
        CHECK(vd_screen_to_ray(&p, huge, huge, ray) == VD_INVALID);
        CHECK_ZERO3(ray);
        ray[0] = ray[1] = ray[2] = 7.0f;
        CHECK(vd_screen_to_ray(&p, 0.0f, huge, ray) == VD_INVALID);
        CHECK_ZERO3(ray);
    }

    /* Equirectangular seam and poles stay finite and round-trip. Longitude is
     * numerically ambiguous at the exact poles, so only latitude is checked. */
    vd_projector eq = vd_projector_create(
        VD_EQUIRECTANGULAR, VD_EQUIRECTANGULAR, 0.0f, 360.0f, 2.0f);
    for (int pole = -1; pole <= 1; pole += 2) {
        float pole_ray[3];
        CHECK(vd_screen_to_ray(&eq, 0.0f, (float)pole, pole_ray) == VD_OK);
        CHECK_NEAR(pole_ray[0] * pole_ray[0] + pole_ray[1] * pole_ray[1] +
                   pole_ray[2] * pole_ray[2], 1.0, 1e-4);
        float px = 9.0f, py = 9.0f;
        CHECK(vd_project_direction(&eq, pole_ray[0], pole_ray[1], pole_ray[2],
              &px, &py) == VD_OK);
        CHECK(isfinite(px));
        CHECK_NEAR(py, (float)pole, 2e-3f);
    }
    check_roundtrip(eq, 0.999f, 0.0f, 2e-3f);
    check_roundtrip(eq, -0.999f, 0.0f, 2e-3f);
    float left[3], right[3];
    CHECK(vd_screen_to_ray(&eq, 0.999f, 0.0f, left) == VD_OK);
    CHECK(vd_screen_to_ray(&eq, -0.999f, 0.0f, right) == VD_OK);
    CHECK_NEAR(left[0], right[0], 0.05);
    CHECK_NEAR(left[1], right[1], 0.05);
    CHECK_NEAR(left[2], right[2], 0.05);

    vd_projector eq_out = vd_projector_create(
        VD_EQUIRECTANGULAR, VD_EQUIRECTANGULAR, 0.0f, 360.0f, 1.0f);
    ray[0] = ray[1] = ray[2] = 5.0f;
    CHECK(vd_screen_to_ray(&eq_out, 0.0f, 0.6f, ray) == VD_INVALID);
    CHECK_ZERO3(ray);
}

static void test_auto_curve(void)
{
    const float aspect = 16.0f / 9.0f;
    const float pairs[][2] = {
        { 89.999f, 90.001f },
        { 159.999f, 160.001f },
        { 299.999f, 300.001f },
    };
    const float ndc[][2] = { { 0.0f, 0.0f }, { 0.6f, 0.3f }, { -0.4f, -0.6f } };
    for (size_t p = 0; p < sizeof(pairs) / sizeof(pairs[0]); p++) {
        vd_projector before = vd_projector_auto(pairs[p][0], aspect);
        vd_projector after = vd_projector_auto(pairs[p][1], aspect);
        for (size_t i = 0; i < sizeof(ndc) / sizeof(ndc[0]); i++) {
            float a[3], b[3];
            CHECK(vd_screen_to_ray(&before, ndc[i][0], ndc[i][1], a) == VD_OK);
            CHECK(vd_screen_to_ray(&after, ndc[i][0], ndc[i][1], b) == VD_OK);
            CHECK_NEAR(a[0], b[0], 0.01);
            CHECK_NEAR(a[1], b[1], 0.01);
            CHECK_NEAR(a[2], b[2], 0.01);
        }
    }

    /* Boundary ownership and smoothstep blend values. */
    vd_projector auto_89 = vd_projector_auto(89.0f, aspect);
    CHECK(auto_89.projection_a == VD_RECTILINEAR);
    CHECK(auto_89.projection_b == VD_RECTILINEAR);
    CHECK(auto_89.blend == 0.0f);

    vd_projector auto_90 = vd_projector_auto(90.0f, aspect);
    CHECK(auto_90.projection_a == VD_RECTILINEAR);
    CHECK(auto_90.projection_b == VD_PANINI);
    CHECK(auto_90.blend == 0.0f);

    vd_projector auto_125 = vd_projector_auto(125.0f, aspect);
    CHECK(auto_125.projection_a == VD_RECTILINEAR);
    CHECK(auto_125.projection_b == VD_PANINI);
    CHECK_NEAR(auto_125.blend, 0.5, 1e-6);

    vd_projector auto_160 = vd_projector_auto(160.0f, aspect);
    CHECK(auto_160.projection_a == VD_PANINI);
    CHECK(auto_160.projection_b == VD_MERCATOR);
    CHECK(auto_160.blend == 0.0f);

    vd_projector auto_230 = vd_projector_auto(230.0f, aspect);
    CHECK(auto_230.projection_a == VD_PANINI);
    CHECK(auto_230.projection_b == VD_MERCATOR);
    CHECK_NEAR(auto_230.blend, 0.5, 1e-6);

    vd_projector auto_300 = vd_projector_auto(300.0f, aspect);
    CHECK(auto_300.projection_a == VD_MERCATOR);
    CHECK(auto_300.projection_b == VD_MERCATOR);
    CHECK(auto_300.blend == 0.0f);

    /* Smoothstep slope is zero at the start of the first segment. */
    vd_projector auto_near_90 = vd_projector_auto(90.01f, aspect);
    CHECK(auto_near_90.blend < 1e-6f);
    for (int f = 0; f <= 360; f += 5) {
        vd_projector p = vd_projector_auto((float)f, aspect);
        CHECK(p.blend >= 0.0f && p.blend <= 1.0f);
        CHECK(projector_all_finite(&p));
    }

    vd_lens_config lens = { VD_LENS_OFF, 100.0f, VD_MERCATOR, VD_PANINI, 1.0f };
    vd_projector off = vd_projector_init(&lens, aspect);
    CHECK(off.projection_a == VD_RECTILINEAR);
    CHECK(off.projection_b == VD_RECTILINEAR);
    CHECK(off.blend == 0.0f);

    lens.mode = VD_LENS_AUTO;
    vd_projector auto_p = vd_projector_init(&lens, aspect);
    CHECK(auto_p.projection_a == VD_RECTILINEAR || auto_p.projection_a == VD_PANINI);

    lens.mode = VD_LENS_MANUAL;
    vd_projector manual = vd_projector_init(&lens, aspect);
    CHECK(manual.projection_a == VD_PANINI);
    CHECK(manual.projection_b == VD_MERCATOR);
    CHECK_NEAR(manual.blend, 0.0, 1e-6);
    CHECK(vd_projector_validate(&manual) == VD_OK);

    /* A NULL lens resolves the auto curve at 90 degrees. */
    vd_projector fallback = vd_projector_init(NULL, aspect);
    CHECK(fallback.projection_a == auto_90.projection_a);
    CHECK(fallback.projection_b == auto_90.projection_b);
    CHECK_NEAR(fallback.blend, auto_90.blend, 1e-6);
}

static void test_forward_statuses(void)
{
    const float aspect = 16.0f / 9.0f;
    vd_projector rect = vd_projector_create(
        VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, 100.0f, aspect);
    vd_projector panini = vd_projector_create(
        VD_PANINI, VD_PANINI, 0.0f, 100.0f, aspect);
    vd_projector stereo = vd_projector_create(
        VD_STEREOGRAPHIC, VD_STEREOGRAPHIC, 0.0f, 100.0f, aspect);
    vd_projector mercator = vd_projector_create(
        VD_MERCATOR, VD_MERCATOR, 0.0f, 100.0f, aspect);
    vd_projector equirect = vd_projector_create(
        VD_EQUIRECTANGULAR, VD_EQUIRECTANGULAR, 0.0f, 100.0f, aspect);
    vd_projector blended = vd_projector_create(
        VD_RECTILINEAR, VD_PANINI, 0.5f, 100.0f, aspect);
    vd_projector blended_reverse = vd_projector_create(
        VD_PANINI, VD_RECTILINEAR, 0.5f, 100.0f, aspect);

    float x = 3.0f, y = 4.0f;
    CHECK(vd_project_direction(&rect, 0.0f, 0.0f, 1.0f, &x, &y) == VD_BEHIND);
    CHECK_ZERO2(x, y);
    x = y = 3.0f;
    CHECK(vd_project_direction(&rect, 0.0f, 0.0f, -1.0f, &x, &y) == VD_OK);
    CHECK_NEAR(x, 0.0, 1e-6);
    CHECK_NEAR(y, 0.0, 1e-6);

    x = y = 3.0f;
    CHECK(vd_project_direction(&panini, 0.0f, 0.0f, 1.0f, &x, &y) == VD_INVALID);
    CHECK_ZERO2(x, y);
    x = y = 3.0f;
    CHECK(vd_project_direction(&panini, 0.0f, 1.0f, 0.0f, &x, &y) == VD_INVALID);
    CHECK_ZERO2(x, y);

    x = y = 3.0f;
    CHECK(vd_project_direction(&stereo, 0.0f, 0.0f, 1.0f, &x, &y) == VD_INVALID);
    CHECK_ZERO2(x, y);

    x = y = 3.0f;
    CHECK(vd_project_direction(&mercator, 0.0f, 1.0f, 0.0f, &x, &y) == VD_INVALID);
    CHECK_ZERO2(x, y);

    /* Equirectangular accepts the vertical axis, centered horizontally. */
    x = y = 3.0f;
    CHECK(vd_project_direction(&equirect, 0.0f, 1.0f, 0.0f, &x, &y) == VD_OK);
    CHECK_NEAR(x, 0.0, 1e-6);
    CHECK(isfinite(y) && y > 0.0f);

    x = y = 3.0f;
    CHECK(vd_project_direction(&blended, 0.0f, 0.0f, 1.0f, &x, &y) == VD_INVALID);
    CHECK_ZERO2(x, y);
    x = y = 3.0f;
    CHECK(vd_project_direction(&blended_reverse, 0.0f, 0.0f, 1.0f, &x, &y) == VD_INVALID);
    CHECK_ZERO2(x, y);

    const float bad_dirs[][3] = {
        { 0.0f, 0.0f, 0.0f },
        { NAN, 0.0f, -1.0f },
        { 0.0f, INFINITY, -1.0f },
        { 0.0f, 0.0f, -INFINITY },
    };
    for (size_t i = 0; i < sizeof(bad_dirs) / sizeof(bad_dirs[0]); i++) {
        for (int proj = 0; proj < VD_PROJECTION_COUNT; proj++) {
            vd_projector p = vd_projector_create(
                (vd_projection)proj, (vd_projection)proj, 0.0f, 100.0f, aspect);
            x = y = 7.0f;
            CHECK(vd_project_direction(&p,
                  bad_dirs[i][0], bad_dirs[i][1], bad_dirs[i][2], &x, &y) == VD_INVALID);
            CHECK_ZERO2(x, y);
        }
    }
}

static void test_magnitude_invariance(void)
{
    const float aspect = 16.0f / 9.0f;
    const struct {
        vd_projection a;
        vd_projection b;
        float blend;
    } cases[] = {
        { VD_RECTILINEAR, VD_RECTILINEAR, 0.0f },
        { VD_PANINI, VD_PANINI, 0.0f },
        { VD_STEREOGRAPHIC, VD_STEREOGRAPHIC, 0.0f },
        { VD_MERCATOR, VD_MERCATOR, 0.0f },
        { VD_EQUIRECTANGULAR, VD_EQUIRECTANGULAR, 0.0f },
        { VD_RECTILINEAR, VD_PANINI, 0.5f },
        { VD_PANINI, VD_MERCATOR, 0.5f },
    };
    const float base[3] = { 0.3f, -0.4f, -0.7f };
    const float scales[] = { 1e-30f, 1e30f };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        vd_projector p = vd_projector_create(
            cases[i].a, cases[i].b, cases[i].blend, 120.0f, aspect);
        float x0 = 0.0f, y0 = 0.0f;
        vd_status status = vd_project_direction(
            &p, base[0], base[1], base[2], &x0, &y0);
        CHECK(status == VD_OK);
        if (status != VD_OK) continue;
        for (size_t s = 0; s < sizeof(scales) / sizeof(scales[0]); s++) {
            float x = 0.0f, y = 0.0f;
            status = vd_project_direction(
                &p, base[0] * scales[s], base[1] * scales[s], base[2] * scales[s],
                &x, &y);
            CHECK(status == VD_OK);
            CHECK_NEAR(x, x0, 2e-4);
            CHECK_NEAR(y, y0, 2e-4);
        }
    }
}

static void test_direct_support(void)
{
    const float aspect = 16.0f / 9.0f;
    vd_projector rect = vd_projector_create(
        VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, 100.0f, aspect);
    CHECK(vd_projector_direct_supported(&rect) == 1);

    /* Nonlinear projections are not safe untessellated, but their vertex
     * mapping can still be directly rasterized when tessellated. */
    for (int proj = VD_PANINI; proj < VD_PROJECTION_COUNT; proj++) {
        vd_projector p = vd_projector_create(
            (vd_projection)proj, (vd_projection)proj, 0.0f, 100.0f, aspect);
        CHECK(vd_projector_direct_supported(&p) == 0);
        CHECK(vd_projector_direct_mapping_supported(&p) == 1);
    }

    vd_projector auto_70 = vd_projector_auto(70.0f, aspect);
    CHECK(vd_projector_direct_supported(&auto_70) == 1);
    CHECK(vd_projector_direct_mapping_supported(&auto_70) == 1);

    vd_projector auto_100 = vd_projector_auto(100.0f, aspect);
    CHECK(vd_projector_direct_supported(&auto_100) == 0);
    CHECK(vd_projector_direct_mapping_supported(&auto_100) == 1);

    vd_projector auto_160 = vd_projector_auto(160.0f, aspect);
    CHECK(vd_projector_direct_supported(&auto_160) == 0);
    CHECK(vd_projector_direct_mapping_supported(&auto_160) == 1);

    vd_projector auto_200 = vd_projector_auto(200.0f, aspect);
    CHECK(vd_projector_direct_supported(&auto_200) == 0);
    CHECK(vd_projector_direct_mapping_supported(&auto_200) == 0);

    vd_projector auto_173 = vd_projector_auto(173.0f, aspect);
    CHECK(vd_projector_direct_supported(&auto_173) == 0);

    vd_projector auto_174 = vd_projector_auto(174.0f, aspect);
    CHECK(vd_projector_direct_supported(&auto_174) == 0);

    vd_projector wide = vd_projector_create(
        VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, 360.0f, aspect);
    CHECK(vd_projector_direct_supported(&wide) == 0);

    vd_projector mercator_wide = vd_projector_create(
        VD_MERCATOR, VD_MERCATOR, 0.0f, 360.0f, aspect);
    CHECK(vd_projector_direct_supported(&mercator_wide) == 0);
    CHECK(vd_projector_direct_mapping_supported(&mercator_wide) == 0);

    /* Equirectangular leaves its latitude domain at wide field of view. */
    vd_projector equirect_wide = vd_projector_create(
        VD_EQUIRECTANGULAR, VD_EQUIRECTANGULAR, 0.0f, 320.0f, aspect);
    CHECK(vd_projector_direct_supported(&equirect_wide) == 0);
    CHECK(vd_projector_direct_mapping_supported(&equirect_wide) == 0);
    CHECK(vd_projector_direct_mapping_supported(&wide) == 0);

    CHECK(vd_projector_direct_supported(NULL) == 0);
    CHECK(vd_projector_direct_mapping_supported(NULL) == 0);

    CHECK(vd_projector_direct_support(&rect) == VD_DIRECT_FULL);
    CHECK(vd_projector_direct_support(&auto_70) == VD_DIRECT_FULL);
    CHECK(vd_projector_direct_support(&auto_100) == VD_DIRECT_CONSTRAINED);
    CHECK(vd_projector_direct_support(&auto_160) == VD_DIRECT_CONSTRAINED);
    CHECK(vd_projector_direct_support(&auto_200) == VD_DIRECT_NONE);
    CHECK(vd_projector_direct_support(&wide) == VD_DIRECT_NONE);
    CHECK(vd_projector_direct_support(NULL) == VD_DIRECT_NONE);
}

static void test_clip(void)
{
    const float aspect = 16.0f / 9.0f;
    const float near_plane = 0.1f;
    const float far_plane = 5000.0f;
    for (int proj = 0; proj < VD_PROJECTION_COUNT; proj++) {
        vd_projector p = vd_projector_create(
            (vd_projection)proj, (vd_projection)proj, 0.0f, 100.0f, aspect);
        float clip[4];
        vd_status state = vd_project_clip(&p, 0.0f, 0.0f, -near_plane,
                                          near_plane, far_plane, clip);
        CHECK(state == VD_OK);
        if (state == VD_OK) {
            CHECK_NEAR(clip[3], near_plane, 1e-6);
            CHECK_NEAR(clip[2] / clip[3], -1.0, 1e-4);
            CHECK_NEAR(clip[0], 0.0, 1e-6);
            CHECK_NEAR(clip[1], 0.0, 1e-6);
        }

        state = vd_project_clip(&p, 0.0f, 0.0f, -far_plane,
                                near_plane, far_plane, clip);
        CHECK(state == VD_OK);
        if (state == VD_OK) {
            CHECK_NEAR(clip[3], far_plane, 1e-4);
            CHECK_NEAR(clip[2] / clip[3], 1.0, 1e-4);
        }

        state = vd_project_clip(&p, 1.0f, 2.0f, -10.0f, near_plane, far_plane, clip);
        CHECK(state == VD_OK);
        if (state == VD_OK) {
            float ndc_x = 0.0f, ndc_y = 0.0f;
            CHECK(vd_project_direction(&p, 1.0f, 2.0f, -10.0f, &ndc_x, &ndc_y) == VD_OK);
            CHECK_NEAR(clip[0] / clip[3], ndc_x, 1e-4);
            CHECK_NEAR(clip[1] / clip[3], ndc_y, 1e-4);
            CHECK_NEAR(clip[3], 10.0, 1e-4);
        }

        state = vd_project_clip(&p, 0.0f, 0.0f, 2.0f, near_plane, far_plane, clip);
        CHECK(state == VD_BEHIND);
        CHECK_ZERO4(clip);
    }

    vd_projector p = vd_projector_create(
        VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, 100.0f, aspect);
    const float bad_planes[][2] = {
        { 0.0f, 100.0f },
        { -0.1f, 100.0f },
        { 100.0f, 100.0f },
        { 100.0f, 10.0f },
        { NAN, 100.0f },
        { 0.1f, NAN },
        { INFINITY, 100.0f },
        { 0.1f, INFINITY },
    };
    for (size_t i = 0; i < sizeof(bad_planes) / sizeof(bad_planes[0]); i++) {
        float clip[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
        CHECK(vd_project_clip(&p, 0.0f, 0.0f, -1.0f,
              bad_planes[i][0], bad_planes[i][1], clip) == VD_INVALID);
        CHECK_ZERO4(clip);
    }
    const float bad_points[][3] = {
        { NAN, 0.0f, -1.0f },
        { 0.0f, INFINITY, -1.0f },
        { 0.0f, 0.0f, -INFINITY },
    };
    for (size_t i = 0; i < sizeof(bad_points) / sizeof(bad_points[0]); i++) {
        float clip[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
        CHECK(vd_project_clip(&p, bad_points[i][0], bad_points[i][1],
              bad_points[i][2], 0.1f, 100.0f, clip) == VD_INVALID);
        CHECK_ZERO4(clip);
    }
}

static void test_curvature(void)
{
    CHECK(vd_projector_curvature(NULL) == 0.0f);

    const float aspect = 16.0f / 9.0f;
    vd_projector rect = vd_projector_create(
        VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, 100.0f, aspect);
    CHECK_NEAR(vd_projector_curvature(&rect), 0.0, 1e-6);

    vd_projector panini = vd_projector_create(
        VD_PANINI, VD_PANINI, 0.0f, 100.0f, aspect);
    CHECK_NEAR(vd_projector_curvature(&panini), 1.0, 1e-6);

    vd_projector blend = vd_projector_create(
        VD_PANINI, VD_MERCATOR, 0.5f, 140.0f, aspect);
    CHECK_NEAR(vd_projector_curvature(&blend), 1.5, 1e-6);

    vd_projector end_a = vd_projector_create(
        VD_PANINI, VD_MERCATOR, 0.0f, 140.0f, aspect);
    CHECK_NEAR(vd_projector_curvature(&end_a), 1.0, 1e-6);

    vd_projector end_b = vd_projector_create(
        VD_PANINI, VD_MERCATOR, 1.0f, 140.0f, aspect);
    CHECK_NEAR(vd_projector_curvature(&end_b), 2.0, 1e-6);
}

static void test_invalid(void)
{
    float ray[3] = { 1.0f, 1.0f, 1.0f };
    CHECK(vd_screen_to_ray(NULL, 0.0f, 0.0f, ray) == VD_INVALID);
    CHECK_ZERO3(ray);
    CHECK(vd_screen_to_ray(NULL, 0.0f, 0.0f, NULL) == VD_INVALID);

    vd_projector p = vd_projector_auto(100.0f, 1.0f);
    CHECK(vd_screen_to_ray(&p, 0.0f, 0.0f, NULL) == VD_INVALID);

    float x = 7.0f, y = 7.0f;
    CHECK(vd_project_direction(&p, 0.0f, 0.0f, 0.0f, &x, &y) == VD_INVALID);
    CHECK_ZERO2(x, y);
    x = y = 7.0f;
    CHECK(vd_project_direction(&p, 0.0f, 0.0f, -1.0f, NULL, &y) == VD_INVALID);
    CHECK(vd_project_direction(&p, 0.0f, 0.0f, -1.0f, &x, NULL) == VD_INVALID);

    float clip[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    CHECK(vd_project_clip(NULL, 0.0f, 0.0f, -1.0f, 0.1f, 100.0f, clip) == VD_INVALID);
    CHECK(vd_project_clip(&p, 0.0f, 0.0f, -1.0f, 0.1f, 100.0f, NULL) == VD_INVALID);
    CHECK(vd_project_clip(&p, 0.0f, 0.0f, -1.0f, 0.1f, 0.1f, clip) == VD_INVALID);

    /* Invalid projection enums fall back to rectilinear. */
    vd_projector fallback = vd_projector_create(
        (vd_projection)99, (vd_projection)-1, 0.0f, 90.0f, 1.0f);
    CHECK(fallback.projection_a == VD_RECTILINEAR);
    CHECK(fallback.projection_b == VD_RECTILINEAR);
}

static void test_glsl(void)
{
    const char *ray = vd_glsl_ray();
    const char *direct = vd_glsl_direct();
    CHECK((ray == NULL) == (direct == NULL));
    if (ray == NULL || direct == NULL) {
        /* CPU-only build intentionally omits embedded snippets. */
        CHECK(ray == NULL && direct == NULL);
        return;
    }
    CHECK(vd_glsl_ray() == ray);
    CHECK(vd_glsl_direct() == direct);
    CHECK(strlen(ray) > 100);
    CHECK(strlen(direct) > 100);
    CHECK(strstr(ray, "vdProjectorUniforms") != NULL);
    CHECK(strstr(ray, "vd_uniforms_ok") != NULL);
    CHECK(strstr(ray, "vd_screen_to_ray_checked") != NULL);
    CHECK(strstr(ray, "vd_screen_to_ray") != NULL);
    CHECK(strstr(ray, "vd_inverse_unorm") != NULL);
    CHECK(strstr(ray, "vec3(0.0)") != NULL);
    CHECK(strstr(direct, "vd_forward_ndc_checked") != NULL);
    CHECK(strstr(direct, "vd_forward_ndc") != NULL);
    CHECK(strstr(direct, "vd_direct_clip_checked") != NULL);
    CHECK(strstr(direct, "vd_direct_clip") != NULL);
    CHECK(strstr(direct, "vec4(0.0)") != NULL);
    CHECK(strstr(ray, "uniform ") == NULL);
    CHECK(strstr(direct, "uniform ") == NULL);
}

static int write_glsl_files(const char *dir)
{
    char path[1024];
    const char *ray = vd_glsl_ray();
    const char *direct = vd_glsl_direct();
    if (ray == NULL || direct == NULL) return 1;

    int n = snprintf(path, sizeof(path), "%s/veduta_ray.frag", dir);
    if (n < 0 || (size_t)n >= sizeof(path)) return 1;
    FILE *f = fopen(path, "wb");
    if (f == NULL) return 1;
    fprintf(f, "#version 330 core\n%s\n", ray);
    fprintf(f,
        "uniform vec2 uNdc;\n"
        "uniform float uAspect;\n"
        "uniform vec4 uScales;\n"
        "uniform ivec2 uProj;\n"
        "uniform float uBlend;\n"
        "uniform float uHfov;\n"
        "out vec4 fragColor;\n"
        "void main() {\n"
        "    vdProjectorUniforms u = vdProjectorUniforms(\n"
        "        uAspect, uScales, uProj.x, uProj.y, uBlend, uHfov);\n"
        "    vec3 ray = vd_screen_to_ray(uNdc, u);\n"
        "    fragColor = vec4(ray, 1.0);\n"
        "}\n");
    if (fclose(f) != 0) return 1;

    n = snprintf(path, sizeof(path), "%s/veduta_direct.vert", dir);
    if (n < 0 || (size_t)n >= sizeof(path)) return 1;
    f = fopen(path, "wb");
    if (f == NULL) return 1;
    fprintf(f, "#version 330 core\n%s\n%s\n", ray, direct);
    fprintf(f,
        "uniform vec3 uViewPos;\n"
        "uniform float uAspect;\n"
        "uniform vec4 uScales;\n"
        "uniform ivec2 uProj;\n"
        "uniform float uBlend;\n"
        "uniform float uHfov;\n"
        "uniform float uNear;\n"
        "uniform float uFar;\n"
        "void main() {\n"
        "    vdProjectorUniforms u = vdProjectorUniforms(\n"
        "        uAspect, uScales, uProj.x, uProj.y, uBlend, uHfov);\n"
        "    vec3 dir = vec3(0.0, 0.0, -1.0);\n"
        "    vec2 ndc = vd_forward_ndc(dir, u);\n"
        "    gl_Position = vd_direct_clip(vec3(ndc, -1.0), u, uNear, uFar);\n"
        "}\n");
    if (fclose(f) != 0) return 1;
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--write-glsl") == 0) {
        if (write_glsl_files(argv[2]) != 0) {
            fprintf(stderr, "failed to write GLSL files\n");
            return 1;
        }
        return 0;
    }
    if (argc != 1) {
        fprintf(stderr, "usage: %s [--write-glsl DIR]\n", argv[0]);
        return 2;
    }

    test_info();
    test_fov();
    test_projection_fov();
    test_scales();
    test_sanitization();
    test_authoritative_state();
    test_malformed_projector();
    test_roundtrips();
    test_blend_contract();
    test_domains_and_overflow();
    test_auto_curve();
    test_forward_statuses();
    test_magnitude_invariance();
    test_curvature();
    test_direct_support();
    test_clip();
    test_invalid();
    test_glsl();

    if (failures != 0) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("all veduta tests passed\n");
    return 0;
}
