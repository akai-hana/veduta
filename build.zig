// SPDX-License-Identifier: MPL-2.0
const std = @import("std");

const c_flags = &.{
    "-std=c99",
    "-Wall",
    "-Wextra",
    "-Wpedantic",
    "-Woverlength-strings",
};
const c_sources = &.{ "src/veduta.c", "src/veduta_glsl.c" };

/// Attach Veduta's C sources, public include path, and libm (when needed).
fn addVedutaC(b: *std.Build, module: *std.Build.Module, target: std.Build.ResolvedTarget) void {
    module.addIncludePath(b.path("include"));
    module.addCSourceFiles(.{ .files = c_sources, .flags = c_flags });
    if (target.result.os.tag != .windows) {
        module.linkSystemLibrary("m", .{});
    }
}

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
    addVedutaC(b, mod, target);

    // Static C library for non-Zig consumers / installation.
    const lib_mod = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libc = true,
    });
    addVedutaC(b, lib_mod, target);
    const lib = b.addLibrary(.{
        .name = "veduta",
        .linkage = .static,
        .root_module = lib_mod,
    });
    b.installArtifact(lib);
    lib.installHeader(b.path("include/veduta.h"), "veduta.h");
    b.installFile("man/veduta.3", "share/man/man3/veduta.3");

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
    addVedutaC(b, c_tests.root_module, target);
    c_tests.root_module.addCSourceFiles(.{
        .files = &.{"tests/test_veduta.c"},
        .flags = c_flags,
    });
    const run_c_tests = b.addRunArtifact(c_tests);

    // Cross-file version consistency, GLSL embedding sync, and GLSL syntax
    // checks rely on POSIX shell scripts; C/Zig tests still run on Windows.
    const test_step = b.step("test", "Run C, Zig, and script tests");
    test_step.dependOn(&run_zig_tests.step);
    test_step.dependOn(&run_c_tests.step);
    if (b.graph.host.result.os.tag != .windows) {
        const run_version_check = b.addSystemCommand(&.{"sh"});
        run_version_check.addFileArg(b.path("tests/test_version.sh"));

        const run_glsl_sync = b.addSystemCommand(&.{"sh"});
        run_glsl_sync.addFileArg(b.path("tests/test_glsl_sync.sh"));

        const run_manpage_check = b.addSystemCommand(&.{"sh"});
        run_manpage_check.addFileArg(b.path("tests/test_manpage.sh"));

        const run_glsl_check = b.addSystemCommand(&.{"sh"});
        run_glsl_check.addFileArg(b.path("tests/test_glsl.sh"));
        run_glsl_check.addArtifactArg(c_tests);

        test_step.dependOn(&run_version_check.step);
        test_step.dependOn(&run_glsl_sync.step);
        test_step.dependOn(&run_manpage_check.step);
        test_step.dependOn(&run_glsl_check.step);
    }
}
