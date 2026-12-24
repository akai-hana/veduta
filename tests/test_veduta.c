/* SPDX-License-Identifier: MPL-2.0 */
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
    if (fabs(a - b) > tol) {
        fprintf(stderr, "FAIL %s:%d: %s (%.7f) != %s (%.7f) tol %g\n",
                file, line, a_expr, a, b_expr, b, tol);
        failures++;
    }
}

#define CHECK(condition) check((condition) != 0, #condition, __FILE__, __LINE__)
#define CHECK_NEAR(a, b, tol) check_near((double)(a), (double)(b), (double)(tol), #a, #b, __FILE__, __LINE__)

static void test_info(void)
{
    for (int i = 0; i < VD_PROJECTION_COUNT; i++) {
        const vd_projection_info *info = vd_projection_info_get((vd_projection)i);
        CHECK(info != NULL);
        CHECK(info->name != NULL && strlen(info->name) > 0);
        CHECK(info->max_hfov_deg > 0.0f);
        CHECK(info->curvature >= 0.0f);
    }
    CHECK(vd_projection_info_get(VD_PANINI)->flags & VD_INFO_ANTIPODE);
    CHECK(vd_projection_info_get(VD_MERCATOR)->flags & VD_INFO_SEAM);
    CHECK(vd_projection_info_get(VD_RECTILINEAR)->flags == 0u);
    CHECK(vd_projection_info_get((vd_projection)99) ==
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
}

static void test_scales(void)
{
    CHECK_NEAR(vd_projection_scale(VD_RECTILINEAR, 90.0f), tanf((float)(M_PI / 4.0)), 1e-5);
    CHECK_NEAR(vd_projection_scale(VD_PANINI, 180.0f), 2.0, 1e-5);
    CHECK_NEAR(vd_projection_scale(VD_STEREOGRAPHIC, 180.0f), 1.0, 1e-5);
    CHECK_NEAR(vd_projection_scale(VD_MERCATOR, 180.0f), (float)(M_PI / 2.0), 1e-5);
    CHECK_NEAR(vd_projection_scale(VD_EQUIRECTANGULAR, 180.0f), (float)(M_PI / 2.0), 1e-5);

    /* Scales stay finite at extreme field of view. */
    for (int i = 0; i < VD_PROJECTION_COUNT; i++) {
        for (int f = 0; f <= 360; f += 30) {
            float scale = vd_projection_scale((vd_projection)i, (float)f);
            CHECK(isfinite(scale));
        }
    }
}

static void check_roundtrip(vd_projector p, float ndc_x, float ndc_y, float tol)
{
    float ray[3];
    vd_status state = vd_screen_to_ray(&p, ndc_x, ndc_y, ray);
    CHECK(state == VD_OK);
    if (state != VD_OK) return;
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
    CHECK(manual.projection_a == VD_MERCATOR);
    CHECK(manual.projection_b == VD_PANINI);
    CHECK_NEAR(manual.blend, 1.0, 1e-6);

    /* A NULL lens resolves the auto curve at 90 degrees. */
    vd_projector fallback = vd_projector_init(NULL, aspect);
    vd_projector auto_90 = vd_projector_auto(90.0f, aspect);
    CHECK(fallback.projection_a == auto_90.projection_a);
    CHECK(fallback.projection_b == auto_90.projection_b);
    CHECK_NEAR(fallback.blend, auto_90.blend, 1e-6);
}

static void test_direct_support(void)
{
    const float aspect = 16.0f / 9.0f;
    vd_projector rect = vd_projector_create(
        VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, 100.0f, aspect);
    CHECK(vd_projector_direct_supported(&rect) == 1);

    /* Nonlinear projections, even pure or lightly blended, are only safe
     * through the inverse-ray warp fallback. */
    for (int proj = VD_PANINI; proj < VD_PROJECTION_COUNT; proj++) {
        vd_projector p = vd_projector_create(
            (vd_projection)proj, (vd_projection)proj, 0.0f, 100.0f, aspect);
        CHECK(vd_projector_direct_supported(&p) == 0);
    }

    vd_projector auto_100 = vd_projector_auto(100.0f, aspect);
    CHECK(vd_projector_direct_supported(&auto_100) == 0);

    vd_projector auto_160 = vd_projector_auto(160.0f, aspect);
    CHECK(vd_projector_direct_supported(&auto_160) == 0);

    vd_projector auto_173 = vd_projector_auto(173.0f, aspect);
    CHECK(vd_projector_direct_supported(&auto_173) == 0);

    vd_projector wide = vd_projector_create(VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, 360.0f, aspect);
    CHECK(vd_projector_direct_supported(&wide) == 0);

    vd_projector mercator_wide = vd_projector_create(
        VD_MERCATOR, VD_MERCATOR, 0.0f, 360.0f, aspect);
    CHECK(vd_projector_direct_supported(&mercator_wide) == 0);

    /* Equirectangular leaves its latitude domain at wide field of view. */
    vd_projector equirect_wide = vd_projector_create(
        VD_EQUIRECTANGULAR, VD_EQUIRECTANGULAR, 0.0f, 320.0f, aspect);
    CHECK(vd_projector_direct_supported(&equirect_wide) == 0);

    CHECK(vd_projector_direct_supported(NULL) == 0);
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
        for (int i = 0; i < 4; i++) CHECK(clip[i] == 0.0f);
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
    CHECK(ray[0] == 0.0f && ray[1] == 0.0f && ray[2] == 0.0f);
    CHECK(vd_screen_to_ray(NULL, 0.0f, 0.0f, NULL) == VD_INVALID);

    vd_projector p = vd_projector_auto(100.0f, 1.0f);
    CHECK(vd_screen_to_ray(&p, 0.0f, 0.0f, NULL) == VD_INVALID);

    float x = 7.0f, y = 7.0f;
    CHECK(vd_project_direction(&p, 0.0f, 0.0f, 0.0f, &x, &y) == VD_INVALID);
    CHECK(x == 0.0f && y == 0.0f);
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
    CHECK(ray != NULL && strlen(ray) > 100);
    CHECK(direct != NULL && strlen(direct) > 100);
    CHECK(strstr(ray, "vd_screen_to_ray") != NULL);
    CHECK(strstr(ray, "vd_inverse_unorm") != NULL);
    CHECK(strstr(direct, "vd_forward_ndc") != NULL);
    CHECK(strstr(direct, "vd_direct_clip") != NULL);
}

int main(void)
{
    test_info();
    test_fov();
    test_scales();
    test_roundtrips();
    test_auto_curve();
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
