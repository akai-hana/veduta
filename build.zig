// SPDX-License-Identifier: MPL-2.0
const std = @import("std");

const c_flags = [_][]const u8{
    "-std=c99",
    "-Wall",
    "-Wextra",
    "-Wpedantic",
    "-Wstrict-prototypes",
    "-Woverlength-strings",
    "-Werror",
};
const c_flags_export = c_flags ++ [_][]const u8{"-DVD_EXPORTS"};
const amalgamation_flags = c_flags ++ [_][]const u8{"-DVEDUTA_IMPLEMENTATION"};

/// Attach Veduta's C sources, public include path, and libm (when needed).
fn addVedutaC(
    b: *std.Build,
    module: *std.Build.Module,
    target: std.Build.ResolvedTarget,
    glsl_source: std.Build.LazyPath,
    exports: bool,
) void {
    module.addIncludePath(b.path("include"));
    const flags: []const []const u8 = if (exports) &c_flags_export else &c_flags;
    module.addCSourceFile(.{
        .file = b.path("src/veduta.c"),
        .flags = flags,
    });
    module.addCSourceFile(.{
        .file = glsl_source,
        .flags = flags,
    });
    if (target.result.os.tag != .windows) {
        module.linkSystemLibrary("m", .{});
    }
}

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});
    const glsl = b.option(bool, "glsl", "Embed GLSL snippets (default: true)") orelse true;
    const shared = b.option(bool, "shared", "Build an installed shared library (default: false)") orelse false;
    const amalgamation = b.option(bool, "amalgamation", "Install the single-header amalgamation (default: false)") orelse false;

    const glsl_source: std.Build.LazyPath = if (glsl)
        b.path("src/veduta_glsl.c")
    else
        b.path("src/veduta_glsl_stub.c");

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
    addVedutaC(b, mod, target, glsl_source, false);

    // C library for non-Zig consumers / installation.
    const lib_mod = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libc = true,
    });
    addVedutaC(b, lib_mod, target, glsl_source, shared);
    const lib = b.addLibrary(.{
        .name = "veduta",
        .linkage = if (shared) .dynamic else .static,
        .root_module = lib_mod,
    });
    b.installArtifact(lib);
    if (amalgamation) {
        lib.installHeader(b.path("single_include/veduta.h"), "veduta.h");
    } else {
        lib.installHeader(b.path("include/veduta.h"), "veduta.h");
        b.installFile("include/veduta_defs.inc", "include/veduta_defs.inc");
    }
    b.installFile("man/veduta.3", "share/man/man3/veduta.3");
    b.installFile("glsl/veduta_defs.glsl", "share/veduta/glsl/veduta_defs.glsl");
    b.installFile("glsl/veduta_ray.glsl", "share/veduta/glsl/veduta_ray.glsl");
    b.installFile("glsl/veduta_direct.glsl", "share/veduta/glsl/veduta_direct.glsl");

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
    addVedutaC(b, c_tests.root_module, target, glsl_source, false);
    c_tests.root_module.addCSourceFiles(.{
        .files = &.{"tests/test_veduta.c"},
        .flags = &c_flags,
    });
    const run_c_tests = b.addRunArtifact(c_tests);

    const property_tests = b.addExecutable(.{
        .name = "test_property",
        .root_module = b.createModule(.{
            .target = target,
            .optimize = optimize,
            .link_libc = true,
        }),
    });
    addVedutaC(b, property_tests.root_module, target, glsl_source, false);
    property_tests.root_module.addCSourceFiles(.{
        .files = &.{"tests/test_property.c"},
        .flags = &c_flags,
    });
    const run_property_tests = b.addRunArtifact(property_tests);

    const amalgamation_tests = b.addExecutable(.{
        .name = "test_amalgamation",
        .root_module = b.createModule(.{
            .target = target,
            .optimize = optimize,
            .link_libc = true,
        }),
    });
    amalgamation_tests.root_module.addIncludePath(b.path("single_include"));
    amalgamation_tests.root_module.addCSourceFile(.{
        .file = b.path("tests/amalgamation_smoke.c"),
        .flags = &amalgamation_flags,
    });
    if (target.result.os.tag != .windows) {
        amalgamation_tests.root_module.linkSystemLibrary("m", .{});
    }
    const run_amalgamation_tests = b.addRunArtifact(amalgamation_tests);

    // Cross-file version, constant, GLSL validation, docs, and manpage checks
    // use portable Python scripts when a host interpreter is available.
    const bench_exe = b.addExecutable(.{
        .name = "veduta_bench",
        .root_module = b.createModule(.{
            .target = target,
            .optimize = optimize,
            .link_libc = true,
        }),
    });
    addVedutaC(b, bench_exe.root_module, target, glsl_source, false);
    bench_exe.root_module.addCSourceFiles(.{
        .files = &.{"bench/bench_veduta.c"},
        .flags = &c_flags,
    });
    const run_bench = b.addRunArtifact(bench_exe);
    const bench_step = b.step("bench", "Run the C microbenchmark");
    bench_step.dependOn(&run_bench.step);

    const test_step = b.step("test", "Run C, Zig, and repository checks");
    test_step.dependOn(&run_zig_tests.step);
    test_step.dependOn(&run_c_tests.step);
    test_step.dependOn(&run_property_tests.step);
    test_step.dependOn(&run_amalgamation_tests.step);
    if (b.findProgram(.{ .names = &.{ "python3", "python" } })) |python| {
        const checks = [_]struct {
            script: []const u8,
            args: []const []const u8,
        }{
            .{ .script = "tests/check_version.py", .args = &.{} },
            .{ .script = "tools/sync_defs.py", .args = &.{"--check"} },
            .{ .script = "tests/check_glsl_constants.py", .args = &.{} },
            .{ .script = "tests/check_docs.py", .args = &.{} },
            .{ .script = "tests/validate_manpage.py", .args = &.{} },
            .{ .script = "tests/validate_glsl.py", .args = &.{} },
            .{ .script = "tools/embed_glsl.py", .args = &.{"--check"} },
            .{ .script = "tests/amalgamation_test.py", .args = &.{} },
        };
        for (checks) |check| {
            const run_check = b.addSystemCommand(&.{python});
            run_check.addFileArg(b.path(check.script));
            for (check.args) |arg| run_check.addArg(arg);
            test_step.dependOn(&run_check.step);
        }
    }
}
