/* SPDX-License-Identifier: MPL-2.0 */
/* Minimal external consumer built against an installed Veduta package. */

#include "veduta.h"

#include <stdio.h>

int main(void)
{
    vd_projector projector = vd_projector_auto(120.0f, 16.0f / 9.0f);
    if (vd_projector_validate(&projector) != VD_OK) return 1;

    float ray[3];
    if (vd_screen_to_ray_checked(&projector, 0.25f, 0.5f, ray) != VD_OK) {
        return 1;
    }

    printf("%s ray=(%.4f, %.4f, %.4f)\n",
           vd_projection_info_get(projector.projection_a)->name,
           ray[0], ray[1], ray[2]);
    return 0;
}
