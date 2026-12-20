// SPDX-License-Identifier: MPL-2.0
const std = @import("std");
const vd = @import("veduta");

test "zig binding basics" {
    const aspect: f32 = 16.0 / 9.0;
    const projector = vd.c.vd_projector_auto(100.0, aspect);
    try std.testing.expect(vd.c.vd_projector_direct_supported(&projector) == 0);
    const rectilinear = vd.c.vd_projector_auto(70.0, aspect);
    try std.testing.expect(vd.c.vd_projector_direct_supported(&rectilinear) == 1);

    var ray: [3]f32 = .{ 0, 0, 0 };
    try std.testing.expect(vd.c.vd_screen_to_ray(&projector, 0.0, 0.0, &ray) == vd.ok);
    try std.testing.expectApproxEqAbs(ray[0], 0.0, 1e-6);
    try std.testing.expectApproxEqAbs(ray[1], 0.0, 1e-6);
    try std.testing.expectApproxEqAbs(ray[2], -1.0, 1e-6);

    try std.testing.expect(vd.glslRay().len > 100);
    try std.testing.expect(vd.glslDirect().len > 100);
}
