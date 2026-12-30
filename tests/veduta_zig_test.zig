// SPDX-License-Identifier: MPL-2.0
const std = @import("std");
const vd = @import("veduta");

test "binding constants and GLSL snippets" {
    const expected_version = "4.2.0";
    try std.testing.expectEqualStrings(expected_version, vd.version);
    try std.testing.expectEqual(@as(u32, 4), vd.version_major);
    try std.testing.expectEqual(@as(u32, 2), vd.version_minor);
    try std.testing.expectEqual(@as(u32, 0), vd.version_patch);
    try std.testing.expect(vd.info_seam == 1);
    try std.testing.expect(vd.info_antipode == 2);
    try std.testing.expect(vd.info_poles == 4);
    try std.testing.expect(vd.direct_none == 0);
    try std.testing.expect(vd.direct_constrained == 1);
    try std.testing.expect(vd.direct_full == 2);

    const ray_opt = vd.glslRay();
    const direct_opt = vd.glslDirect();
    try std.testing.expect((ray_opt == null) == (direct_opt == null));
    if (ray_opt) |ray| {
        const direct = direct_opt.?;
        try std.testing.expect(ray.len > 100);
        try std.testing.expect(direct.len > 100);
        try std.testing.expect(ray[ray.len] == 0);
        try std.testing.expect(direct[direct.len] == 0);
        try std.testing.expect(std.mem.indexOf(u8, ray, "vd_screen_to_ray_checked") != null);
        try std.testing.expect(std.mem.indexOf(u8, ray, "vdProjectorUniforms") != null);
        try std.testing.expect(std.mem.indexOf(u8, ray, "vd_depth_to_clip_z") != null);
        try std.testing.expect(std.mem.indexOf(u8, ray, "vd_depth_to_ndc_z") != null);
        try std.testing.expect(std.mem.indexOf(u8, direct, "vd_direct_clip_checked") != null);
        try std.testing.expect(std.mem.indexOf(u8, direct, "vd_direct_clip_range_checked") != null);
        try std.testing.expect(std.mem.indexOf(u8, ray, "uniform ") == null);
        try std.testing.expect(std.mem.indexOf(u8, direct, "uniform ") == null);
    }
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
    try std.testing.expect(vd.c.vd_projector_validate(&projector) == vd.ok);
    try std.testing.expect(vd.c.vd_projector_direct_support(&projector) == vd.direct_constrained);
    const rectilinear = vd.c.vd_projector_auto(70.0, aspect);
    try std.testing.expect(vd.c.vd_projector_direct_support(&rectilinear) == vd.direct_full);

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

test "projector sanitization, snapshots, and malformed rejection" {
    const nan = std.math.nan(f32);
    const inf = std.math.inf(f32);
    const sanitized = vd.c.vd_projector_create(
        vd.panini,
        vd.mercator,
        nan,
        nan,
        inf,
    );
    try std.testing.expect(vd.c.vd_projector_validate(&sanitized) == vd.ok);
    try std.testing.expectEqual(@as(f32, 0.0), sanitized.blend);
    try std.testing.expectEqual(@as(f32, 90.0), sanitized.hfov_deg);
    try std.testing.expectEqual(@as(f32, vd.max_aspect), sanitized.aspect);
    try std.testing.expect(std.math.isFinite(sanitized.scale_a) and sanitized.scale_a > 0.0);
    try std.testing.expect(std.math.isFinite(sanitized.scale_b) and sanitized.scale_b > 0.0);

    var uniforms: vd.ProjectionUniforms = undefined;
    try std.testing.expect(vd.c.vd_projector_uniforms(&sanitized, &uniforms) == vd.ok);
    try std.testing.expectEqual(sanitized.scale_a, uniforms.scale_a);
    try std.testing.expectEqual(sanitized.scale_b, uniforms.scale_b);
    try std.testing.expectEqual(@as(f32, sanitized.aspect), uniforms.aspect);
    try std.testing.expectEqual(@as(c_int, @intCast(sanitized.projection_a)), uniforms.projection_a);

    const reversed = vd.c.vd_projector_create(
        vd.equirectangular,
        vd.rectilinear,
        0.25,
        110.0,
        2.0,
    );
    try std.testing.expect(reversed.projection_a == vd.rectilinear);
    try std.testing.expect(reversed.projection_b == vd.equirectangular);
    try std.testing.expectApproxEqAbs(reversed.blend, 0.75, 1e-6);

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
    try std.testing.expect(vd.c.vd_projector_validate(&bad) == vd.invalid);
    var bad_uniforms: vd.ProjectionUniforms = .{
        .aspect = 1.0,
        .scale_a = 1.0,
        .scale_b = 1.0,
        .projection_a = 1,
        .projection_b = 2,
        .blend = 0.5,
    };
    try std.testing.expect(vd.c.vd_projector_uniforms(&bad, &bad_uniforms) == vd.invalid);
    try std.testing.expectEqual(@as(f32, 0.0), bad_uniforms.aspect);
    var ray: [3]f32 = .{ 1, 1, 1 };
    try std.testing.expect(vd.c.vd_screen_to_ray_checked(&bad, 0.0, 0.0, &ray) == vd.invalid);
    try std.testing.expectEqual([3]f32{ 0, 0, 0 }, ray);

    var x: f32 = 1.0;
    var y: f32 = 1.0;
    try std.testing.expect(vd.c.vd_project_direction_checked(&bad, 0.0, 0.0, -1.0, &x, &y) == vd.invalid);
    try std.testing.expectEqual(@as(f32, 0.0), x);
    try std.testing.expectEqual(@as(f32, 0.0), y);
    try std.testing.expect(vd.c.vd_projector_direct_support(&bad) == vd.direct_none);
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

    var clip_z: f32 = 0.0;
    var ndc_z: f32 = 0.0;
    try std.testing.expect(vd.c.vd_depth_to_clip_z(
        vd.depth_opengl,
        0.1,
        0.1,
        100.0,
        &clip_z,
    ) == vd.ok);
    try std.testing.expectApproxEqAbs(clip_z, -0.1, 1e-5);
    try std.testing.expect(vd.c.vd_depth_to_ndc_z(
        vd.depth_zero_to_one,
        0.1,
        0.1,
        100.0,
        &ndc_z,
    ) == vd.ok);
    try std.testing.expectApproxEqAbs(ndc_z, 0.0, 1e-5);
    try std.testing.expect(vd.c.vd_depth_to_ndc_z(
        vd.depth_zero_to_one,
        100.0,
        0.1,
        100.0,
        &ndc_z,
    ) == vd.ok);
    try std.testing.expectApproxEqAbs(ndc_z, 1.0, 1e-5);
    clip = .{ 1, 2, 3, 4 };
    try std.testing.expect(vd.c.vd_project_clip_range(
        &rect,
        0.0,
        0.0,
        -0.1,
        0.1,
        100.0,
        vd.depth_zero_to_one,
        &clip,
    ) == vd.ok);
    try std.testing.expectApproxEqAbs(clip[2] / clip[3], 0.0, 1e-5);
    clip = .{ 1, 2, 3, 4 };
    try std.testing.expect(vd.c.vd_project_clip_range_checked(
        &rect,
        0.0,
        0.0,
        -100.0,
        0.1,
        100.0,
        vd.depth_zero_to_one,
        &clip,
    ) == vd.ok);
    try std.testing.expectApproxEqAbs(clip[2] / clip[3], 1.0, 1e-5);
    clip = .{ 1, 2, 3, 4 };
    try std.testing.expect(vd.c.vd_project_clip_range(
        &rect,
        0.0,
        0.0,
        -1.0,
        0.1,
        100.0,
        @as(vd.DepthRange, 9),
        &clip,
    ) == vd.invalid);
    try std.testing.expectEqual([4]f32{ 0, 0, 0, 0 }, clip);

    const auto_90 = vd.c.vd_projector_auto(90.0, aspect);
    try std.testing.expectEqual(vd.rectilinear, auto_90.projection_a);
    try std.testing.expectEqual(vd.panini, auto_90.projection_b);
    try std.testing.expectEqual(@as(f32, 0.0), auto_90.blend);

    const auto_125 = vd.c.vd_projector_auto(125.0, aspect);
    try std.testing.expectApproxEqAbs(auto_125.blend, 0.5, 1e-6);
    const auto_100 = vd.c.vd_projector_auto(100.0, aspect);
    const auto_70 = vd.c.vd_projector_auto(70.0, aspect);
    try std.testing.expect(vd.c.vd_projector_direct_support(&auto_100) == vd.direct_constrained);
    try std.testing.expect(vd.c.vd_projector_direct_support(&auto_70) == vd.direct_full);
}
