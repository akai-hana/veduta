/* SPDX-License-Identifier: MPL-2.0 */
/* Minimal CPU inverse-mapping example. */

#include "veduta.h"

#include <math.h>
#include <stdio.h>

int main(void)
{
    const float aspect = 16.0f / 9.0f;
    vd_projector projector = vd_projector_auto(120.0f, aspect);
    if (vd_projector_validate(&projector) != VD_OK) {
        fprintf(stderr, "invalid projector\n");
        return 1;
    }

    vd_projection_uniforms u;
    if (vd_projector_uniforms(&projector, &u) != VD_OK) {
        fprintf(stderr, "cannot build shader snapshot\n");
        return 1;
    }

    printf("projection: %s -> %s blend=%.3f\n",
           vd_projection_info_get(projector.projection_a)->name,
           vd_projection_info_get(projector.projection_b)->name,
           projector.blend);
    printf("snapshot: aspect=%.3f scale_a=%.6f scale_b=%.6f\n",
           u.aspect, u.scale_a, u.scale_b);

    static const float samples[][2] = {
        { 0.0f, 0.0f }, { 0.5f, 0.25f }, { -0.75f, 0.5f },
        { 0.9f, -0.8f }, { 0.0f, 1.0f }
    };
    for (int i = 0; i < (int)(sizeof(samples) / sizeof(samples[0])); i++) {
        float ray[3];
        vd_status status = vd_screen_to_ray_checked(
            &projector, samples[i][0], samples[i][1], ray);
        if (status != VD_OK) {
            printf("ndc (%.2f, %.2f) -> failure (%d)\n",
                   samples[i][0], samples[i][1], (int)status);
            continue;
        }
        float ndc_x = 0.0f, ndc_y = 0.0f;
        vd_status back = vd_project_direction_checked(
            &projector, ray[0], ray[1], ray[2], &ndc_x, &ndc_y);
        printf("ndc (%.2f, %.2f) -> ray (%.4f, %.4f, %.4f) -> ndc (%.4f, %.4f) [%d]\n",
               samples[i][0], samples[i][1],
               ray[0], ray[1], ray[2], ndc_x, ndc_y, (int)back);
    }
    return 0;
}
