/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <string.h>

#ifdef VEDUTA_AMALGAMATION
#  define VEDUTA_IMPLEMENTATION
#endif
#include "veduta.h"

static unsigned long string_hash(const char *text) {
    unsigned long value = 1469598103934665603UL;
    if (text == NULL) {
        return 0UL;
    }
    while (*text != '\0') {
        value ^= (unsigned long)(unsigned char)*text++;
        value *= 1099511628211UL;
    }
    return value;
}

static void print_projector(const char *label, vd_projector projector) {
    vd_projection_uniforms uniforms;
    vd_status uniform_status;

    printf("projector %s valid=%d support=%d fields=", label,
           (int)vd_projector_validate(&projector),
           (int)vd_projector_direct_support(&projector));
    printf("%d,%d,%.9g,%.9g,%.9g,%.9g,%.9g,%d ",
           (int)projector.projection_a,
           (int)projector.projection_b,
           projector.blend,
           projector.hfov_deg,
           projector.aspect,
           projector.scale_a,
           projector.scale_b,
           (int)projector.direct_support);

    memset(&uniforms, 0xa5, sizeof(uniforms));
    uniform_status = vd_projector_uniforms(&projector, &uniforms);
    printf("uniforms=%d", (int)uniform_status);
    if (uniform_status == VD_OK) {
        printf(":%.9g,%.9g,%.9g,%d,%d,%.9g",
               uniforms.aspect,
               uniforms.scale_a,
               uniforms.scale_b,
               uniforms.projection_a,
               uniforms.projection_b,
               uniforms.blend);
    }
    printf("\n");
}

static void print_mapping(const char *label, const vd_projector *projector) {
    static const float samples[5][2] = {
        {0.0f, 0.0f},
        {0.25f, -0.5f},
        {-0.75f, 0.35f},
        {1.0f, 1.0f},
        {-1.0f, 0.9f}
    };
    size_t i;

    for (i = 0; i < sizeof(samples) / sizeof(samples[0]); i++) {
        float ray[3] = {9.0f, 9.0f, 9.0f};
        vd_status ray_status = vd_screen_to_ray(
            projector, samples[i][0], samples[i][1], ray);
        float ndc_x = 9.0f;
        float ndc_y = 9.0f;
        vd_status dir_status = vd_project_direction(
            projector, ray[0], ray[1], ray[2], &ndc_x, &ndc_y);
        if (ray_status != VD_OK) {
            ray[0] = ray[1] = ray[2] = 0.0f;
        }
        if (dir_status != VD_OK) {
            ndc_x = ndc_y = 0.0f;
        }
        printf("map %s %lu ray=%d:%.9g,%.9g,%.9g dir=%d:%.9g,%.9g\n",
               label, (unsigned long)i,
               (int)ray_status, ray[0], ray[1], ray[2],
               (int)dir_status, ndc_x, ndc_y);
    }
}

static void print_clip(const char *label, const vd_projector *projector) {
    static const float points[4][3] = {
        {0.0f, 0.0f, -0.25f},
        {0.3f, 0.2f, -1.0f},
        {-0.5f, -0.4f, -10.0f},
        {0.1f, 0.2f, 2.0f}
    };
    static const vd_depth_range ranges[2] = {
        VD_DEPTH_OPENGL, VD_DEPTH_ZERO_TO_ONE
    };
    size_t p;
    size_t r;

    for (p = 0; p < sizeof(points) / sizeof(points[0]); p++) {
        for (r = 0; r < sizeof(ranges) / sizeof(ranges[0]); r++) {
            float clip[4] = {9.0f, 9.0f, 9.0f, 9.0f};
            vd_status status = vd_project_clip_range(
                projector, points[p][0], points[p][1], points[p][2],
                0.1f, 100.0f, ranges[r], clip);
            printf("clip %s %lu/%lu status=%d", label,
                   (unsigned long)p, (unsigned long)r, (int)status);
            if (status != VD_OK) {
                memset(clip, 0, sizeof(clip));
            }
            printf(":%.9g,%.9g,%.9g,%.9g\n",
                   clip[0], clip[1], clip[2], clip[3]);
        }
    }
}

int main(void) {
    static const vd_projection projections[VD_PROJECTION_COUNT] = {
        VD_RECTILINEAR, VD_PANINI, VD_STEREOGRAPHIC, VD_MERCATOR,
        VD_EQUIRECTANGULAR, VD_EQUIDISTANT, VD_EQUISOLID
    };
    static const vd_depth_range ranges[3] = {
        VD_DEPTH_OPENGL, VD_DEPTH_ZERO_TO_ONE, (vd_depth_range)9
    };
    static const float depths[5] = {0.25f, 1.0f, 5.0f, 10.0f, 3.4e38f};
    static const float hfovs[5] = {1.0f, 70.0f, 100.0f, 160.0f, 360.0f};
    const float aspect = 16.0f / 9.0f;
    const char *ray_glsl = vd_glsl_ray();
    const char *direct_glsl = vd_glsl_direct();
    vd_projector auto_projector;
    vd_projector manual_projector;
    vd_projector reversed_projector;
    vd_projector malformed_projector;
    size_t i;
    size_t r;

    printf("version %d.%d.%d\n",
           VD_VERSION_MAJOR, VD_VERSION_MINOR, VD_VERSION_PATCH);
    for (i = 0; i < (size_t)VD_PROJECTION_COUNT; i++) {
        const vd_projection_info *info =
            vd_projection_info_get(projections[i]);
        printf("info %d %s %.9g %.9g %u\n", (int)projections[i],
               info->name, info->max_hfov_deg, info->curvature, info->flags);
        printf("fov %d %.9g %.9g %.9g\n", (int)projections[i],
               vd_projection_hfov_to_vfov(projections[i], 100.0f, aspect),
               vd_projection_vfov_to_hfov(projections[i], 70.0f, aspect),
               vd_projection_scale(projections[i], 100.0f));
    }
    printf("info-invalid %s %.9g %.9g %u\n",
           vd_projection_info_get((vd_projection)99)->name,
           vd_projection_info_get((vd_projection)99)->max_hfov_deg,
           vd_projection_info_get((vd_projection)99)->curvature,
           vd_projection_info_get((vd_projection)99)->flags);

    for (i = 0; i < sizeof(hfovs) / sizeof(hfovs[0]); i++) {
        char label[32];
        auto_projector = vd_projector_auto(hfovs[i], aspect);
        snprintf(label, sizeof(label), "auto%lu", (unsigned long)i);
        print_projector(label, auto_projector);
        print_mapping(label, &auto_projector);
    }

    auto_projector = vd_projector_auto(100.0f, aspect);
    manual_projector = vd_projector_create(
        VD_PANINI, VD_MERCATOR, 0.35f, 120.0f, aspect);
    reversed_projector = vd_projector_create(
        VD_MERCATOR, VD_PANINI, 0.65f, 120.0f, aspect);
    print_projector("manual", manual_projector);
    print_projector("reversed", reversed_projector);
    print_mapping("manual", &manual_projector);
    print_clip("manual", &manual_projector);

    malformed_projector = manual_projector;
    malformed_projector.scale_a = 0.0f;
    {
        float ray[3] = {7.0f, 7.0f, 7.0f};
        float clip[4] = {7.0f, 7.0f, 7.0f, 7.0f};
        printf("malformed validate=%d support=%d ray=%d clip=%d\n",
               (int)vd_projector_validate(&malformed_projector),
               (int)vd_projector_direct_support(&malformed_projector),
               (int)vd_screen_to_ray_checked(
                   &malformed_projector, 0.1f, 0.2f, ray),
               (int)vd_project_clip_range_checked(
                   &malformed_projector, 0.0f, 0.0f, -1.0f,
                   0.1f, 100.0f, VD_DEPTH_ZERO_TO_ONE, clip));
    }

    for (i = 0; i < 5; i++) {
        volatile float depth = depths[i];
        volatile float near_plane = 0.1f;
        volatile float far_plane = 100.0f;
        float clip_z = 9.0f;
        float ndc_z = 9.0f;
        vd_status c_status = vd_depth_to_clip_z(
            VD_DEPTH_OPENGL, depth, near_plane, far_plane, &clip_z);
        vd_status n_status = vd_depth_to_ndc_z(
            VD_DEPTH_ZERO_TO_ONE, depth, near_plane, far_plane, &ndc_z);
        printf("depth %lu %d:%.9g %d:%.9g\n", (unsigned long)i,
               (int)c_status, c_status == VD_OK ? clip_z : 0.0f,
               (int)n_status, n_status == VD_OK ? ndc_z : 0.0f);
    }
    for (r = 0; r < sizeof(ranges) / sizeof(ranges[0]); r++) {
        float clip_z = 9.0f;
        float ndc_z = 9.0f;
        vd_status c_status = vd_depth_to_clip_z(
            ranges[r], 1.0f, 0.1f, 100.0f, &clip_z);
        vd_status n_status = vd_depth_to_ndc_z(
            ranges[r], 1.0f, 10.0f, 5.0f, &ndc_z);
        printf("depth-range %lu %d:%.9g %d:%.9g\n", (unsigned long)r,
               (int)c_status, c_status == VD_OK ? clip_z : 0.0f,
               (int)n_status, n_status == VD_OK ? ndc_z : 0.0f);
    }
    {
        float clip[4] = {9.0f, 9.0f, 9.0f, 9.0f};
        printf("clip-valid %d ", (int)vd_project_clip(
            &auto_projector, 0.2f, 0.1f, -2.0f, 0.1f, 100.0f, clip));
        printf("%.9g %.9g %.9g %.9g\n",
               clip[0], clip[1], clip[2], clip[3]);
        clip[0] = clip[1] = clip[2] = clip[3] = 9.0f;
        printf("clip-checked-invalid %d ", (int)vd_project_clip_checked(
            &malformed_projector, 0.2f, 0.1f, -2.0f, 0.1f, 100.0f, clip));
        printf("%.9g %.9g %.9g %.9g\n",
               clip[0], clip[1], clip[2], clip[3]);
    }

    printf("glsl %lu %lu %lu %lu\n",
           (unsigned long)(ray_glsl == NULL ? 0 : strlen(ray_glsl)),
           string_hash(ray_glsl),
           (unsigned long)(direct_glsl == NULL ? 0 : strlen(direct_glsl)),
           string_hash(direct_glsl));
    return 0;
}
