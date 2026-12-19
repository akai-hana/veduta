// SPDX-License-Identifier: MPL-2.0
const std = @import("std");

const c_flags = &.{ "-std=c99", "-Wall", "-Wextra" };
const c_sources = &.{ "src/veduta.c", "src/veduta_glsl.c" };

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});

    // Zig 0.17 removed @cImport; translate the public header into a module.
    const translate_c = b.addTranslateC(.{
        .root_source_file = b.path("include/veduta.h"),
        .target = target,
        .optimize = optimize,
    });
    translate_c.addIncludePath(b.path("include"));
    const c_mod = translate_c.addModule("veduta_c");

    // Zig module: imports the translated header and pulls in the C sources.
    const mod = b.addModule("veduta", .{
        .root_source_file = b.path("bindings/veduta.zig"),
        .target = target,
        .optimize = optimize,
        .link_libc = true,
    });
    mod.addImport("veduta_c", c_mod);
    mod.addIncludePath(b.path("include"));
    mod.addCSourceFiles(.{ .files = c_sources, .flags = c_flags });
    if (target.result.os.tag != .windows) {
        mod.linkSystemLibrary("m", .{});
    }

    // Static C library for non-Zig consumers / installation.
    const lib_mod = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libc = true,
    });
    lib_mod.addIncludePath(b.path("include"));
    lib_mod.addCSourceFiles(.{ .files = c_sources, .flags = c_flags });
    if (target.result.os.tag != .windows) {
        lib_mod.linkSystemLibrary("m", .{});
    }
    const lib = b.addLibrary(.{
        .name = "veduta",
        .linkage = .static,
        .root_module = lib_mod,
    });
    b.installArtifact(lib);
    lib.installHeader(b.path("include/veduta.h"), "veduta.h");

    // Zig tests.
    const zig_tests = b.addTest(.{
        .root_module = b.createModule(.{
            .root_source_file = b.path("tests/veduta_zig_test.zig"),
            .target = target,
            .optimize = optimize,
        }),
    });
    zig_tests.root_module.addImport("veduta", mod);
    const run_zig_tests = b.addRunArtifact(zig_tests);

    // C tests, built with the system C compiler (or zig cc as fallback).
    const c_tests = b.addExecutable(.{
        .name = "test_veduta",
        .root_module = b.createModule(.{
            .target = target,
            .optimize = optimize,
            .link_libc = true,
        }),
    });
    c_tests.root_module.addIncludePath(b.path("include"));
    c_tests.root_module.addCSourceFiles(.{
        .files = &.{ "src/veduta.c", "src/veduta_glsl.c", "tests/test_veduta.c" },
        .flags = c_flags,
    });
    if (target.result.os.tag != .windows) {
        c_tests.root_module.linkSystemLibrary("m", .{});
    }
    const run_c_tests = b.addRunArtifact(c_tests);

    const test_step = b.step("test", "Run C and Zig tests");
    test_step.dependOn(&run_zig_tests.step);
    test_step.dependOn(&run_c_tests.step);
}
