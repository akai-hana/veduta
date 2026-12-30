/* SPDX-License-Identifier: MPL-2.0 */
/* Forward/direct-rasterization example with cached support classification. */

#include "veduta.h"

#include <math.h>
#include <stdio.h>

static const char *support_name(vd_direct_support support)
{
    switch (support) {
    case VD_DIRECT_FULL: return "full";
    case VD_DIRECT_CONSTRAINED: return "constrained";
    default: return "none";
    }
}

int main(void)
{
    const float aspect = 16.0f / 9.0f;
    vd_projector rect = vd_projector_create(
        VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, 90.0f, aspect);
    vd_projector panini = vd_projector_create(
        VD_PANINI, VD_PANINI, 0.0f, 120.0f, aspect);
    vd_projector blend = vd_projector_create(
        VD_RECTILINEAR, VD_PANINI, 0.5f, 120.0f, aspect);

    printf("rectilinear direct support: %s\n",
           support_name(vd_projector_direct_support(&rect)));
    printf("panini direct support: %s\n",
           support_name(vd_projector_direct_support(&panini)));
    printf("blended direct support: %s\n",
           support_name(vd_projector_direct_support(&blend)));

    /* Project a small grid of view directions as vertices would be. */
    const float near_plane = 0.1f;
    const float far_plane = 100.0f;
    int ok = 0;
    for (int y = -2; y <= 2; y++) {
        for (int x = -2; x <= 2; x++) {
            float view_x = (float)x * 0.25f;
            float view_y = (float)y * 0.25f;
            float view_z = -2.0f;
            float clip[4];
            vd_status status = vd_project_clip_range_checked(
                &panini, view_x, view_y, view_z,
                near_plane, far_plane, VD_DEPTH_ZERO_TO_ONE, clip);
            if (status == VD_OK) {
                ok++;
                if (x == 0 && y == 0) {
                    printf("center clip: (%.4f, %.4f, %.4f, %.4f)\n",
                           clip[0], clip[1], clip[2], clip[3]);
                }
            }
        }
    }
    printf("projected %d/25 panini vertices with zero-to-one depth\n", ok);
    return ok == 25 ? 0 : 1;
}
