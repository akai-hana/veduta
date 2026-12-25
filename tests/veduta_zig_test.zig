// SPDX-License-Identifier: MPL-2.0
const std = @import("std");
const vd = @import("veduta");

test "binding constants and GLSL snippets" {
    const expected_version = "1.0.0";
    try std.testing.expectEqualStrings(expected_version, vd.version);
    try std.testing.expectEqual(@as(u32, 1), vd.version_major);
    try std.testing.expectEqual(@as(u32, 0), vd.version_minor);
    try std.testing.expectEqual(@as(u32, 0), vd.version_patch);
    try std.testing.expect(vd.info_seam == 1);
    try std.testing.expect(vd.info_antipode == 2);
    try std.testing.expect(vd.info_poles == 4);

    const ray = vd.glslRay();
    const direct = vd.glslDirect();
    try std.testing.expect(ray.len > 100 and ray.len < 4095);
    try std.testing.expect(direct.len > 100 and direct.len < 4095);
    try std.testing.expect(ray[ray.len] == 0);
    try std.testing.expect(direct[direct.len] == 0);
    try std.testing.expect(std.mem.indexOf(u8, ray, "vd_screen_to_ray") != null);
    try std.testing.expect(std.mem.indexOf(u8, direct, "vd_direct_clip") != null);
    try std.testing.expect(std.mem.indexOf(u8, ray, "uniform") == null);
    try std.testing.expect(std.mem.indexOf(u8, direct, "uniform") == null);
}

test "projection-aware FOV conversions" {
    const aspect: f32 = 16.0 / 9.0;
    const vfov = vd.c.vd_projection_hfov_to_vfov(vd.stereographic, 100.0, aspect);
    const hfov = vd.c.vd_projection_vfov_to_hfov(vd.stereographic, vfov, aspect);
    try std.testing.expectApproxEqAbs(hfov, 100.0, 1e-3);

    try std.testing.expectEqual(
        vd.c.vd_projection_hfov_to_vfov(vd.mercator, 90.0, aspect),
        vd.c.vd_projection_hfov_to_vfov(vd.mercator, std.math.nan(f32), aspect),
    );
    try std.testing.expectEqual(
        vd.c.vd_projection_hfov_to_vfov(vd.panini, 90.0, aspect),
        vd.c.vd_projection_hfov_to_vfov(vd.panini, std.math.nan(f32), aspect),
    );
    try std.testing.expect(
        vd.c.vd_projection_vfov_to_hfov(vd.rectilinear, 200.0, aspect) <=
            vd.max_hfov_deg,
    );
    try std.testing.expect(vd.c.vd_projection_hfov_to_vfov(vd.equirectangular, 100.0, aspect) >=
        vd.min_vfov_deg);
    try std.testing.expect(vd.c.vd_projection_hfov_to_vfov(vd.equirectangular, 100.0, aspect) <=
        vd.max_vfov_deg);
}

test "zig binding basics" {
    const aspect: f32 = 16.0 / 9.0;
    const projector = vd.c.vd_projector_auto(100.0, aspect);
    try std.testing.expect(vd.c.vd_projector_direct_supported(&projector) == 0);
    try std.testing.expect(vd.c.vd_projector_direct_mapping_supported(&projector) == 1);
    const rectilinear = vd.c.vd_projector_auto(70.0, aspect);
    try std.testing.expect(vd.c.vd_projector_direct_supported(&rectilinear) == 1);
    try std.testing.expect(vd.c.vd_projector_direct_mapping_supported(&rectilinear) == 1);

    var ray: [3]f32 = .{ 0, 0, 0 };
    try std.testing.expect(vd.c.vd_screen_to_ray(&projector, 0.0, 0.0, &ray) == vd.ok);
    try std.testing.expectApproxEqAbs(ray[0], 0.0, 1e-6);
    try std.testing.expectApproxEqAbs(ray[1], 0.0, 1e-6);
    try std.testing.expectApproxEqAbs(ray[2], -1.0, 1e-6);

    var out_x: f32 = 0.0;
    var out_y: f32 = 0.0;
    try std.testing.expect(vd.c.vd_project_direction(
        &projector,
        ray[0],
        ray[1],
        ray[2],
        &out_x,
        &out_y,
    ) == vd.ok);
    try std.testing.expectApproxEqAbs(out_x, 0.0, 1e-5);
    try std.testing.expectApproxEqAbs(out_y, 0.0, 1e-5);
}

test "projector sanitization and malformed rejection" {
    const nan = std.math.nan(f32);
    const inf = std.math.inf(f32);
    const sanitized = vd.c.vd_projector_create(
        vd.panini,
        vd.mercator,
        nan,
        nan,
        inf,
    );
    try std.testing.expectEqual(@as(f32, 0.0), sanitized.blend);
    try std.testing.expectEqual(@as(f32, 90.0), sanitized.hfov_deg);
    try std.testing.expectEqual(@as(f32, vd.max_aspect), sanitized.aspect);
    for (sanitized.scale) |scale| {
        try std.testing.expect(std.math.isFinite(scale) and scale > 0.0);
    }

    const clamped = vd.c.vd_projector_create(
        vd.panini,
        vd.panini,
        -inf,
        -10.0,
        0.0,
    );
    try std.testing.expectEqual(@as(f32, 0.0), clamped.blend);
    try std.testing.expectEqual(@as(f32, vd.min_hfov_deg), clamped.hfov_deg);
    try std.testing.expectEqual(@as(f32, vd.min_aspect), clamped.aspect);
    try std.testing.expect(vd.c.vd_projection_scale(vd.panini, 0.0) > 0.0);

    var bad = sanitized;
    bad.aspect = nan;
    var ray: [3]f32 = .{ 1, 1, 1 };
    try std.testing.expect(vd.c.vd_screen_to_ray(&bad, 0.0, 0.0, &ray) == vd.invalid);
    try std.testing.expectEqual([3]f32{ 0, 0, 0 }, ray);

    var x: f32 = 1.0;
    var y: f32 = 1.0;
    try std.testing.expect(vd.c.vd_project_direction(&bad, 0.0, 0.0, -1.0, &x, &y) == vd.invalid);
    try std.testing.expectEqual(@as(f32, 0.0), x);
    try std.testing.expectEqual(@as(f32, 0.0), y);
    try std.testing.expect(vd.c.vd_projector_curvature(&bad) == 0.0);
    try std.testing.expect(vd.c.vd_projector_direct_supported(&bad) == 0);
    try std.testing.expect(vd.c.vd_projector_direct_mapping_supported(&bad) == 0);
}

test "statuses, auto curve, and clip validation" {
    const aspect: f32 = 16.0 / 9.0;
    const rect = vd.c.vd_projector_create(vd.rectilinear, vd.rectilinear, 0.0, 100.0, aspect);
    var x: f32 = 1.0;
    var y: f32 = 1.0;
    try std.testing.expect(vd.c.vd_project_direction(&rect, 0.0, 0.0, 1.0, &x, &y) == vd.behind);
    try std.testing.expectEqual(@as(f32, 0.0), x);
    try std.testing.expectEqual(@as(f32, 0.0), y);

    var clip: [4]f32 = .{ 1, 2, 3, 4 };
    try std.testing.expect(vd.c.vd_project_clip(&rect, 0.0, 0.0, -1.0, 0.1, 0.1, &clip) == vd.invalid);
    try std.testing.expectEqual([4]f32{ 0, 0, 0, 0 }, clip);
    try std.testing.expect(vd.c.vd_project_clip(&rect, 0.0, 0.0, -1.0, 0.1, 100.0, &clip) == vd.ok);

    const auto_90 = vd.c.vd_projector_auto(90.0, aspect);
    try std.testing.expectEqual(vd.rectilinear, auto_90.projection_a);
    try std.testing.expectEqual(vd.panini, auto_90.projection_b);
    try std.testing.expectEqual(@as(f32, 0.0), auto_90.blend);

    const auto_125 = vd.c.vd_projector_auto(125.0, aspect);
    try std.testing.expectApproxEqAbs(auto_125.blend, 0.5, 1e-6);
    try std.testing.expect(vd.c.vd_projector_direct_supported(&vd.c.vd_projector_auto(100.0, aspect)) == 0);
    try std.testing.expect(vd.c.vd_projector_direct_supported(&vd.c.vd_projector_auto(70.0, aspect)) == 1);
}
