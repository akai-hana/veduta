/* SPDX-License-Identifier: MPL-2.0 */
/* Deterministic property and malformed-input fuzz tests for Veduta. */

#include "veduta.h"

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                           \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
            failures++;                                                       \
        }                                                                     \
    } while (0)

static uint64_t rng_state = UINT64_C(0x9e3779b97f4a7c15);

static uint32_t rnd32(void)
{
    uint64_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    rng_state = x;
    return (uint32_t)(x >> 16);
}

static float bits_to_float(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static float special_float(void)
{
    static const float specials[] = {
        0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 2.0f,
        FLT_MAX, -FLT_MAX, FLT_MIN, -FLT_MIN, 1e-45f, -1e-45f,
        NAN, -NAN, INFINITY, -INFINITY
    };
    uint32_t pick = rnd32() % 5u;
    if (pick == 0u) {
        return specials[rnd32() % (uint32_t)(sizeof(specials) / sizeof(specials[0]))];
    }
    if (pick == 1u) {
        return (float)(int32_t)rnd32() * 1e-3f;
    }
    return bits_to_float(rnd32());
}

static int is_zero3(const float v[3])
{
    return v[0] == 0.0f && v[1] == 0.0f && v[2] == 0.0f;
}

static int is_zero2(float x, float y)
{
    return x == 0.0f && y == 0.0f;
}

static int is_zero4(const float v[4])
{
    return v[0] == 0.0f && v[1] == 0.0f &&
           v[2] == 0.0f && v[3] == 0.0f;
}

static vd_projector random_malformed_projector(void)
{
    vd_projector p;
    p.projection_a = (vd_projection)((int)(rnd32() % 11u) - 2);
    p.projection_b = (vd_projection)((int)(rnd32() % 11u) - 2);
    p.blend = special_float();
    p.hfov_deg = special_float();
    p.aspect = special_float();
    p.scale_a = special_float();
    p.scale_b = special_float();
    p.direct_support = (vd_direct_support)(rnd32() % 5u);
    return p;
}

static void check_projector_contracts(const vd_projector *p)
{
    float ndc_x = special_float();
    float ndc_y = special_float();
    float dir_x = special_float();
    float dir_y = special_float();
    float dir_z = special_float();
    float near_plane = special_float();
    float far_plane = special_float();
    vd_depth_range range = (vd_depth_range)(rnd32() % 4u);

    vd_status valid = vd_projector_validate(p);
    CHECK(valid == VD_OK || valid == VD_INVALID);

    vd_projection_uniforms u;
    memset(&u, 0xA5, sizeof(u));
    vd_status us = vd_projector_uniforms(p, &u);
    if (valid == VD_OK) {
        CHECK(us == VD_OK);
        CHECK(u.aspect == p->aspect);
        CHECK(u.scale_a == p->scale_a);
        CHECK(u.scale_b == p->scale_b);
        CHECK(u.projection_a == (int)p->projection_a);
        CHECK(u.projection_b == (int)p->projection_b);
        CHECK(u.blend == p->blend);
    } else {
        CHECK(us == VD_INVALID);
        CHECK(u.aspect == 0.0f && u.scale_a == 0.0f && u.scale_b == 0.0f &&
              u.projection_a == 0 && u.projection_b == 0 && u.blend == 0.0f);
    }

    vd_direct_support support = vd_projector_direct_support(p);
    CHECK(support == VD_DIRECT_NONE || support == VD_DIRECT_CONSTRAINED ||
          support == VD_DIRECT_FULL);
    if (valid != VD_OK) CHECK(support == VD_DIRECT_NONE);

    float ray[3] = { 7.0f, 7.0f, 7.0f };
    vd_status rs = vd_screen_to_ray(p, ndc_x, ndc_y, ray);
    CHECK(rs == VD_OK || rs == VD_INVALID);
    if (rs != VD_OK) CHECK(is_zero3(ray));
    else CHECK(isfinite(ray[0]) && isfinite(ray[1]) && isfinite(ray[2]));

    float checked_ray[3] = { 7.0f, 7.0f, 7.0f };
    vd_status crs = vd_screen_to_ray_checked(p, ndc_x, ndc_y, checked_ray);
    if (valid != VD_OK) {
        CHECK(crs == VD_INVALID);
        CHECK(is_zero3(checked_ray));
    } else {
        CHECK(crs == rs);
        CHECK(memcmp(ray, checked_ray, sizeof(ray)) == 0);
    }

    float out_x = 7.0f, out_y = 7.0f;
    vd_status ds = vd_project_direction(p, dir_x, dir_y, dir_z, &out_x, &out_y);
    CHECK(ds == VD_OK || ds == VD_BEHIND || ds == VD_INVALID);
    if (ds != VD_OK) CHECK(is_zero2(out_x, out_y));
    else CHECK(isfinite(out_x) && isfinite(out_y));

    float checked_x = 7.0f, checked_y = 7.0f;
    vd_status cds = vd_project_direction_checked(
        p, dir_x, dir_y, dir_z, &checked_x, &checked_y);
    if (valid != VD_OK) {
        CHECK(cds == VD_INVALID);
        CHECK(is_zero2(checked_x, checked_y));
    } else {
        CHECK(cds == ds);
        CHECK(out_x == checked_x && out_y == checked_y);
    }

    float clip[4] = { 7.0f, 7.0f, 7.0f, 7.0f };
    vd_status cls = vd_project_clip_range(
        p, dir_x, dir_y, dir_z, near_plane, far_plane, range, clip);
    CHECK(cls == VD_OK || cls == VD_BEHIND || cls == VD_INVALID);
    if (cls != VD_OK) CHECK(is_zero4(clip));
    else CHECK(isfinite(clip[0]) && isfinite(clip[1]) &&
               isfinite(clip[2]) && isfinite(clip[3]));

    float checked_clip[4] = { 7.0f, 7.0f, 7.0f, 7.0f };
    vd_status ccls = vd_project_clip_range_checked(
        p, dir_x, dir_y, dir_z, near_plane, far_plane, range, checked_clip);
    if (valid != VD_OK) {
        CHECK(ccls == VD_INVALID);
        CHECK(is_zero4(checked_clip));
    } else {
        CHECK(ccls == cls);
        CHECK(memcmp(clip, checked_clip, sizeof(clip)) == 0);
    }

    float depth = special_float();
    float z = 7.0f;
    vd_status zs = vd_depth_to_clip_z(range, depth, near_plane, far_plane, &z);
    CHECK(zs == VD_OK || zs == VD_INVALID);
    if (zs != VD_OK) CHECK(z == 0.0f);
    else CHECK(isfinite(z));
}

static void test_fuzz_malformed_projectors(void)
{
    for (int i = 0; i < 3000; i++) {
        vd_projector p = random_malformed_projector();
        check_projector_contracts(&p);
    }
}

static void test_fuzz_mutated_valid_projectors(void)
{
    static const float blends[] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f };
    for (int i = 0; i < 2000; i++) {
        vd_projection a = (vd_projection)(rnd32() % VD_PROJECTION_COUNT);
        vd_projection b = (vd_projection)(rnd32() % VD_PROJECTION_COUNT);
        float blend = blends[rnd32() % 5u];
        float hfov = 1.0f + (float)(rnd32() % 3600u) * 0.1f;
        float aspect = 0.5f + (float)(rnd32() % 300u) * 0.01f;
        vd_projector p = vd_projector_create(a, b, blend, hfov, aspect);
        CHECK(vd_projector_validate(&p) == VD_OK);

        if ((rnd32() % 2u) == 0u) {
            switch (rnd32() % 8u) {
            case 0: p.projection_a = (vd_projection)((int)(rnd32() % 11u) - 2); break;
            case 1: p.projection_b = (vd_projection)((int)(rnd32() % 11u) - 2); break;
            case 2: p.blend = special_float(); break;
            case 3: p.hfov_deg = special_float(); break;
            case 4: p.aspect = special_float(); break;
            case 5: p.scale_a = special_float(); break;
            case 6: p.scale_b = special_float(); break;
            default: p.direct_support = (vd_direct_support)(rnd32() % 5u); break;
            }
        }
        check_projector_contracts(&p);
    }
}

static void test_constructor_sanitization(void)
{
    for (int i = 0; i < 1000; i++) {
        vd_projection a = (vd_projection)((int)(rnd32() % 11u) - 2);
        vd_projection b = (vd_projection)((int)(rnd32() % 11u) - 2);
        vd_projector p = vd_projector_create(
            a, b, special_float(), special_float(), special_float());
        CHECK(vd_projector_validate(&p) == VD_OK);
        CHECK(p.projection_a <= p.projection_b);
        CHECK(p.blend >= 0.0f && p.blend <= 1.0f && isfinite(p.blend));
        CHECK(p.hfov_deg >= VD_MIN_HFOV_DEG && p.hfov_deg <= VD_MAX_HFOV_DEG);
        CHECK(p.aspect >= VD_MIN_ASPECT && p.aspect <= VD_MAX_ASPECT);

        vd_projector auto_p = vd_projector_auto(special_float(), special_float());
        CHECK(vd_projector_validate(&auto_p) == VD_OK);
        CHECK(auto_p.hfov_deg >= VD_MIN_HFOV_DEG &&
              auto_p.hfov_deg <= VD_MAX_HFOV_DEG);
    }
}

static void test_extreme_inputs(void)
{
    static const float extremes[] = {
        0.0f, -0.0f, 1.0f, -1.0f, 1e-45f, -1e-45f, FLT_MIN, -FLT_MIN,
        FLT_MAX, -FLT_MAX, NAN, -NAN, INFINITY, -INFINITY
    };
    const int count = (int)(sizeof(extremes) / sizeof(extremes[0]));
    vd_projector p = vd_projector_auto(120.0f, 16.0f / 9.0f);
    for (int i = 0; i < count; i++) {
        for (int j = 0; j < count; j++) {
            float ray[3] = { 1.0f, 2.0f, 3.0f };
            vd_status s = vd_screen_to_ray(&p, extremes[i], extremes[j], ray);
            CHECK(s == VD_OK || s == VD_INVALID);
            if (s != VD_OK) CHECK(is_zero3(ray));
            else CHECK(isfinite(ray[0]) && isfinite(ray[1]) && isfinite(ray[2]));

            float x = 1.0f, y = 2.0f;
            s = vd_project_direction(
                &p, extremes[i], extremes[j], extremes[(i + j) % count], &x, &y);
            CHECK(s == VD_OK || s == VD_BEHIND || s == VD_INVALID);
            if (s != VD_OK) CHECK(is_zero2(x, y));
            else CHECK(isfinite(x) && isfinite(y));
        }
        float clip[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
        vd_status s = vd_project_clip_range(
            &p, extremes[i], extremes[(i + 1) % count],
            extremes[(i + 2) % count], extremes[(i + 3) % count],
            extremes[(i + 4) % count], VD_DEPTH_OPENGL, clip);
        CHECK(s == VD_OK || s == VD_BEHIND || s == VD_INVALID);
        if (s != VD_OK) CHECK(is_zero4(clip));
    }
}

static void test_random_roundtrips(void)
{
    for (int proj = 0; proj < VD_PROJECTION_COUNT; proj++) {
        for (int i = 0; i < 400; i++) {
            float x = special_float();
            float y = special_float();
            float z = special_float();
            if (!isfinite(x) || !isfinite(y) || !isfinite(z) ||
                (x == 0.0f && y == 0.0f && z == 0.0f)) {
                continue;
            }
            double len = sqrt((double)x * x + (double)y * y + (double)z * z);
            if (!isfinite(len) || len == 0.0) continue;
            float nx = (float)(x / len);
            float ny = (float)(y / len);
            float nz = (float)(z / len);
            if (!isfinite(nx) || !isfinite(ny) || !isfinite(nz)) continue;

            vd_projector p = vd_projector_create(
                (vd_projection)proj, (vd_projection)proj, 0.0f, 120.0f, 1.6f);
            float ndc_x, ndc_y;
            if (vd_project_direction(&p, nx, ny, nz, &ndc_x, &ndc_y) != VD_OK) {
                continue;
            }
            float ray[3];
            if (vd_screen_to_ray(&p, ndc_x, ndc_y, ray) != VD_OK) continue;
            double dot = (double)ray[0] * nx + (double)ray[1] * ny +
                         (double)ray[2] * nz;
            CHECK(dot > 0.995);
        }
    }

    /* Blended projections use a finite-difference Newton solve. */
    static const struct {
        vd_projection a, b;
        float blend;
        float hfov;
    } blends[] = {
        { VD_RECTILINEAR, VD_PANINI, 0.5f, 100.0f },
        { VD_PANINI, VD_MERCATOR, 0.5f, 160.0f },
        { VD_STEREOGRAPHIC, VD_EQUIRECTANGULAR, 0.5f, 100.0f },
        { VD_EQUIDISTANT, VD_EQUISOLID, 0.5f, 140.0f }
    };
    for (int b = 0; b < (int)(sizeof(blends) / sizeof(blends[0])); b++) {
        vd_projector p = vd_projector_create(
            blends[b].a, blends[b].b, blends[b].blend, blends[b].hfov, 1.6f);
        for (int i = 0; i < 100; i++) {
            float x = (float)((int)(rnd32() % 2001u) - 1000) * 0.001f;
            float y = (float)((int)(rnd32() % 2001u) - 1000) * 0.001f;
            float z = 0.2f + (float)(rnd32() % 1000u) * 0.001f;
            double len = sqrt((double)x * x + (double)y * y + (double)z * z);
            float nx = (float)(x / len), ny = (float)(y / len), nz = (float)(z / len);
            float ndc_x, ndc_y;
            if (vd_project_direction(&p, nx, ny, nz, &ndc_x, &ndc_y) != VD_OK) {
                continue;
            }
            float ray[3];
            if (vd_screen_to_ray(&p, ndc_x, ndc_y, ray) != VD_OK) continue;
            double dot = (double)ray[0] * nx + (double)ray[1] * ny +
                         (double)ray[2] * nz;
            CHECK(dot > 0.98);
        }
    }
}

int main(void)
{
    test_fuzz_malformed_projectors();
    test_fuzz_mutated_valid_projectors();
    test_constructor_sanitization();
    test_extreme_inputs();
    test_random_roundtrips();
    if (failures != 0) {
        fprintf(stderr, "property tests failed: %d\n", failures);
        return 1;
    }
    printf("property tests passed\n");
    return 0;
}
