<div align="center">

# Veduta
###### Nonlinear camera projections for real-time graphics.

<img alt="projection examples" src="https://github.com/user-attachments/assets/2210e897-7ab8-4b5d-bbb3-17000eda88c8" />

</div>

---

# Contents

- [Introduction](#introduction)
  - [Features](#features)
  - [Conventions](#conventions)
  - [Sanitization and statuses](#sanitization-and-statuses)
- [Build](#build)
  - [C / CMake](#c--cmake)
  - [Zig](#zig)
- [Usage](#usage)
  - [C](#c)
  - [GLSL](#glsl)
- [License](#license)

---

# Introduction

Veduta is a small, dependency-free C99 library for nonlinear camera projections. It provides CPU projection math and matching GLSL 330 snippets for rectilinear, Panini, stereographic, Mercator, and equirectangular projections, with smooth blending between any two. It has no renderer backend and no ray tracing: you can rasterize geometry directly at native resolution through the vertex stage, or fall back to an inverse-ray warp when the lens sees behind the camera.

The API is plain C structs and functions with no heap allocation and no mutable global state (only read-only static projection metadata and shader source strings), so it is easy to wrap from other languages. A thin Zig binding is included. The API is documented in the installed [`veduta(3)` man page](man/veduta.3) (`man 3 veduta` after installation, or `man ./man/veduta.3` from a checkout).

## Features

- Rectilinear, Panini, stereographic, Mercator, and equirectangular projections.
- Lens modes:
  - `VD_LENS_OFF`: plain rectilinear.
  - `VD_LENS_AUTO`: dynamic FOV curve (inspired by [Flex FOV](https://github.com/shaunlebron/flex-fov)), based on horizontal FOV in degrees. Each segment uses smoothstep easing, so blend value and slope are continuous at the breakpoints:
    - `< 90`: rectilinear,
    - `[90, 160)`: rectilinear to Panini blend,
    - `[160, 300)`: Panini to Mercator blend,
    - `>= 300`: Mercator.
  - `VD_LENS_MANUAL`: any projection pair with a blend weight.
- Projector setup: `vd_projector_init` resolves a projector from a lens config, `vd_projector_create` builds one from two projections and a blend weight, and `vd_projector_auto` builds one for the dynamic FOV curve. Constructors sanitize all inputs and never return NaN or Inf.
- `vd_projection_info_get` returns a static-lifetime projection's name, maximum horizontal FOV, curvature hint, and domain flags (seam, antipode singularity, poles).
- Closed-form inverse mapping (display NDC to unit camera-local ray, `vd_screen_to_ray`) and forward mapping (direction to display NDC, `vd_project_direction`); blended pairs use a short 2D Newton solve. Invalid domains, singularities, and non-finite results fail with a documented status instead of propagating NaN.
- View-space clip projection (`vd_project_clip`) for the direct vertex path, with near/far validation and standard OpenGL depth.
- `vd_projector_direct_supported` reports whether a lens is safe for direct rasterization without tessellating for projection curvature:
  - the resolved projection is purely rectilinear,
  - every sampled display ray points clearly forward, and
  - the forward mapping round-trips without crossing a seam or singularity.
- `vd_projector_direct_mapping_supported` checks the same finite/forward/round-trip display grid regardless of projection curvature. It allows direct vertex clipping of tessellated Panini, stereographic, Mercator, equirectangular, and blended lenses when the mapping stays well-defined across the display.
- GLSL 330 source snippets:
  - `vd_glsl_ray()`: inverse mapping (`vd_screen_to_ray`), plus internal inverse helpers used by forward blending.
  - `vd_glsl_direct()`: forward mapping (`vd_forward_ndc`, `vd_direct_clip`). Requires `vd_glsl_ray()` first.
- Projection-aware FOV conversions: `vd_projection_hfov_to_vfov` and `vd_projection_vfov_to_hfov` convert between horizontal and vertical FOV for each projection's mapping and supported range at a given display aspect. The older `vd_hfov_to_vfov` and `vd_vfov_to_hfov` remain as rectilinear pinhole helpers clamped to `[1, 178]` for backward compatibility. `vd_projection_scale` returns a projection's scale for a given FOV, and `vd_projector` stores these scales for the GLSL snippets.

## Conventions

- NDC is OpenGL style: `x` right in `[-1, 1]`, `y` up in `[-1, 1]`.
- Camera-local view space is OpenGL view space: `x` right, `y` up, `z` backward; the camera looks down `-z`.
- FOV means the display's horizontal field of view, in degrees. The vertical NDC extent follows the projector's display aspect ratio, so the same horizontal FOV maps consistently at any window shape.
- The GLSL `scales` vector is `(rectilinear, panini, stereographic, linear)`, from `vd_projector.scale`. Mercator and equirectangular share the linear scale.
- Projection enum values match the GLSL `ivec2 projections` indices: `0` rectilinear, `1` Panini, `2` stereographic, `3` Mercator, `4` equirectangular.
- Forward mapping ignores direction magnitude: any finite nonzero direction maps the same as its normalized unit vector, including tiny and huge magnitudes.
- Curvature is a relative tessellation hint (0 for rectilinear; higher values want denser subdivision near the camera), not a required mesh resolution.

## Sanitization and statuses

Constructors never return an invalid projector:

| Input | Sanitization |
| --- | --- |
| Horizontal FOV | NaN becomes `90`; finite values clamp to `[VD_MIN_HFOV_DEG, VD_MAX_HFOV_DEG]` = `[1, 360]`. |
| Aspect | NaN becomes `VD_MIN_ASPECT`; finite values clamp to `[VD_MIN_ASPECT, VD_MAX_ASPECT]` = `[0.001, 1000]`. |
| Blend | NaN becomes `0`; infinities clamp to `0` or `1`; finite values clamp to `[0, 1]`. |
| Projection enum | Invalid values fall back to `VD_RECTILINEAR`. |
| Lens mode | Invalid values fall back to `VD_LENS_OFF`. |

Mapping functions validate the projector again, so a manually mutated projector with non-finite/out-of-range fields (`blend`, `hfov_deg`, `aspect`, invalid projection indices) or any scale that is non-finite or `< 1e-6` returns `VD_INVALID` and zeroes its outputs. `vd_projector_curvature` returns `0`, and both `vd_projector_direct_supported` and `vd_projector_direct_mapping_supported` return `0`, for malformed projectors.

The legacy FOV conversion helpers are rectilinear-only, sanitize the aspect as above, clamp inputs and outputs to `[1, 178]` degrees, and replace NaN angles with `90` degrees. The projection-aware `vd_projection_hfov_to_vfov` and `vd_projection_vfov_to_hfov` sanitize the angle and aspect the same way (vertical angles clamp to `[VD_MIN_VFOV_DEG, VD_MAX_VFOV_DEG]` = `[0.001, 360]`), respect each projection's mapping and maximum horizontal FOV, fall back to rectilinear for invalid projection enums, and saturate unreachable vertical angles to the projection's maximum horizontal FOV. Equirectangular vertical FOV saturates at 180 degrees when the display reaches past the poles. `vd_projection_scale` sanitizes the FOV, clamps it to the projection's maximum supported FOV, and always returns a finite positive scale.

Status semantics:

- `vd_screen_to_ray` returns only `VD_OK` or `VD_INVALID`. On `VD_INVALID` (bad projector, non-finite NDC, out-of-domain/seam/pole/overflow sample, or degenerate ray), the output ray is zeroed. Exhausted Mercator `sinh` and huge NDC values fail cleanly rather than returning NaN. Equirectangular longitude is numerically ambiguous at the exact poles.
- `vd_project_direction` returns `VD_OK`, `VD_BEHIND` for a pure rectilinear direction at or behind the camera, or `VD_INVALID` for zero/non-finite directions, malformed projectors, pure nonlinear singularities (such as the Panini/stereographic antipode or Mercator poles), or a failed blended solve. On any non-OK status both outputs are zeroed.
- `vd_project_clip` requires finite `near_plane > 0` and `far_plane > near_plane`; invalid planes or points return `VD_INVALID`. Points with `-view_z <= 0` return `VD_BEHIND`. Output is standard OpenGL clip space with depth NDC in `[-1, 1]`; on non-OK all four components are zeroed. For nonlinear projections the x/y mapping is not projective across a triangle, so tessellate geometry finely; the depth formula remains standard.
- Output buffers must not alias inputs or each other.

The NaN/Inf validation above assumes IEEE 754 semantics. Avoid `-ffast-math`/`-Ofast` when compiling Veduta or code that passes potentially invalid values into it.

---

# Build

## C / CMake

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Tests are built by default only when Veduta is the top-level CMake project; use `-DVEDUTA_BUILD_TESTS=ON/OFF` to override. `-DVEDUTA_ENABLE_SANITIZERS=ON` enables AddressSanitizer and UBSan with GCC/Clang.

When Python 3 is available, the same portable checks run on Linux, macOS, and Windows: C API tests, version consistency across the header/CMake/Zig manifest/Zig test, GLSL embedding sync for `src/veduta_glsl.c`, `glslangValidator` syntax checks for both snippets (set `GLSLANG_VALIDATOR` to select a validator executable; otherwise the check reports a skip when none is installed), man page lint with `mandoc`/`groff` or a structural fallback, and an install smoke test that relocates the installed prefix and builds/runs a CMake `find_package(veduta CONFIG REQUIRED)` consumer plus a pkg-config consumer when available. Without Python, CMake runs only the C tests.

When GLFW and OpenGL development files are available, CMake also builds the optional `veduta_glsl_parity` test on Linux, macOS, and Windows. It evaluates both snippets on a real OpenGL 3.3 context and compares their results against the C API, and reports a CTest skip (`77`) when no context can be created. On Windows, the OpenGL 3.3 entry points are loaded dynamically through GLFW. Disable building the parity test with `-DVEDUTA_BUILD_GL_PARITY_TESTS=OFF`. On headless Linux, run the tests through a virtual display (`xvfb-run -a ctest --test-dir build --output-on-failure`) so the parity test executes instead of skipping; CI does this.

CI runs both the CMake and Zig suites on Linux, macOS, and Windows, with sanitizer builds on Linux and macOS. Dependencies are installed natively per platform (`apt` with Mesa/Xvfb, Homebrew GLFW/glslang on macOS, and pinned official GLFW/glslang archives on Windows), so the parity test is compiled everywhere and all package checks run on each desktop OS.

`glsl/veduta_ray.glsl` and `glsl/veduta_direct.glsl` are the canonical shader sources. After editing them, regenerate `src/veduta_glsl.c`:

```sh
python3 tools/embed_glsl.py
```

Or compile directly:

```sh
cc -std=c99 -O2 -Iinclude src/veduta.c src/veduta_glsl.c your_app.c -lm
```

Install and consume with CMake:

```sh
cmake --install build --prefix /usr/local
```

The install includes the static library, public header, `veduta(3)` manual page, CMake package (`vedutaConfig.cmake` exporting `veduta::veduta`), and a relocatable `veduta.pc` for pkg-config:

```cmake
find_package(veduta CONFIG REQUIRED)
target_link_libraries(your_app PRIVATE veduta::veduta)
```

```sh
cc app.c $(pkg-config --cflags --libs --static veduta) -o app
```

## Zig

Veduta requires Zig `0.17.1` or newer. Run the full test step (C tests and Zig tests, plus cross-platform version consistency, GLSL embedding sync, man page, and GLSL validation checks when Python 3 and the required tools are available), then build the static library, header, and man page into `zig-out/`:

```sh
zig build test
zig build
```

`zig build` by itself builds and installs the library/header/man page; `zig build test` is the separate test step. When Python 3 is found on the host, `zig build test` runs the same repository checks on Linux, macOS, and Windows; otherwise it still runs the C and Zig tests.

Add Veduta to a Zig project (`build.zig.zon`):

```zig
.dependencies = .{
    .veduta = .{
        .url = "git+https://github.com/akai-hana/veduta#<commit>",
        .hash = "<hash>",
    },
},
```

`zig fetch --save` with that URL fills in the hash.

Then in `build.zig`:

```zig
const veduta_dep = b.dependency("veduta", .{
    .target = target,
    .optimize = optimize,
});
exe.root_module.addImport("veduta", veduta_dep.module("veduta"));
```

The `veduta` module bundles the C sources and exposes the translated C API as `@import("veduta").c`, convenience enum/flag/version constants, plus `glslRay()` / `glslDirect()` helpers returning null-terminated slices. The consuming executable needs libc (and libm on non-Windows targets, which the module requests automatically).

---

# Usage

## C

Resolve a projector once per frame, then use it for either mapping or to choose a raster path:

```c
#include <veduta.h>

/* Resolve once per frame. */
vd_lens_config lens = {
    .mode = VD_LENS_AUTO,
    .fov_deg = 120.0f,
    .projection_a = VD_RECTILINEAR,
    .projection_b = VD_RECTILINEAR,
    .blend = 0.0f,
};
vd_projector proj = vd_projector_init(&lens, aspect);

/* Inverse warp fallback: display pixel -> camera-local ray. */
float ray[3];
if (vd_screen_to_ray(&proj, ndc_x, ndc_y, ray) == VD_OK) {
    /* ray is a unit vector from the camera through that display pixel. */
} else {
    /* Invalid projector/input or outside the map domain: ray was zeroed. */
}

/* Forward mapping: camera-local direction -> display NDC. */
float out_x, out_y;
vd_status status = vd_project_direction(
    &proj, dir_x, dir_y, dir_z, &out_x, &out_y);
if (status == VD_OK) {
    /* out_x/out_y are display NDC. */
} else if (status == VD_BEHIND) {
    /* Pure rectilinear direction at/behind the camera; outputs were zeroed. */
} else {
    /* VD_INVALID: singularity, out of domain, or bad input; outputs zeroed. */
}

/* Direct raster path decision. */
if (vd_projector_direct_supported(&proj)) {
    /* untessellated direct projection: use vd_glsl_direct() in a vertex shader */
} else if (vd_projector_direct_mapping_supported(&proj)) {
    /* tessellated nonlinear direct projection: tessellate finely, then use
     * vd_glsl_direct() in a vertex shader */
} else {
    /* use vd_glsl_ray() in a fullscreen warp shader */
}
```

`vd_projector_direct_supported` is a conservative heuristic: it rejects nonlinear/blended lenses, samples a `(VD_DIRECT_GRID_STEPS + 1)^2` = `9x9` grid over NDC `[-1, 1]`, requires `-ray.z > VD_DIRECT_MIN_FORWARD_Z` (`0.05`) at every sample, and requires forward/inverse round-trip error `<= VD_DIRECT_ROUNDTRIP_TOL` (`2e-3`). `vd_projector_direct_mapping_supported` runs the same sampled grid check without rejecting nonlinear projections, so it can approve tessellated direct vertex clipping for moderate nonlinear lenses. It is still only a display-grid heuristic: geometry outside the display can cross a seam or singularity, and `vd_direct_clip` can still return its zero sentinel for behind/invalid vertices. The constants are public macros under `VD_DIRECT_*` and are used only by these C heuristics; they are not GLSL thresholds or uniforms.

## GLSL

The snippets take explicit values, so the caller owns its uniform layout. Both are plain GLSL 330 functions with no uniforms, inputs, or outputs of their own. They must be concatenated in order: `vd_glsl_ray()` first, then `vd_glsl_direct()`, after `#version 330`.

Contract highlights:

- The snippets validate the same ranges as the C API for values passed to them: aspect in `[VD_MIN_ASPECT, VD_MAX_ASPECT]`, scales finite and `>= 1e-6`, valid projection indices, finite inputs, finite blend in `[0, 1]`, and `near_plane > 0` with `far_plane > near_plane`. They do not receive `hfov_deg`, so that projector field is validated only by the C API/constructors.
- Sentinel values on failure: `vd_screen_to_ray` returns `vec3(0)`; `vd_forward_ndc` returns `vec2(0)`; `vd_direct_clip` returns `vec4(0)`. Note that `vec2(0)` is also the valid projection of the optical axis, so use the C status API when you need to distinguish failure from a center-axis hit. Valid rays are unit vectors (forward is `-z`). Treat `vd_direct_clip`'s `vec4(0)` as a failure sentinel: test for it and discard/degenerate the primitive or substitute an off-frustum position (such as `vec4(2.0, 2.0, 2.0, 1.0)`); do not rely on uploading `w = 0` as a portable clipping mechanism.
- Direction magnitude is ignored by `vd_forward_ndc`, so its NDC x/y outputs are invariant to direction scale. `vd_direct_clip` also normalizes direction for x/y NDC mapping, but its full clip output depends on view-space position: clip x/y/w depend on depth and clip z also depends on depth. Normalize camera-local positions beforehand if magnitude-independent clip coordinates are required.
- The snippets are self-contained declarations with `vd_` internal helpers. Keep `vd_glsl_ray()` ahead of `vd_glsl_direct()` so forward-blending helpers are defined.

### Direct vertex shader

Pass the camera-local vertex position and the camera near/far planes:

```glsl
// after #version 330 and both snippets (vd_glsl_ray() then vd_glsl_direct())
// matView, matModel and vertexPosition stand in for your own uniforms and input

uniform vec4 uScales;   // vd_projector.scale
uniform ivec2 uProj;    // (projection_a, projection_b)
uniform float uBlend;   // vd_projector.blend
uniform float uAspect;  // vd_projector.aspect
uniform float uNear;
uniform float uFar;

void main() {
    vec3 view_pos = (matView * matModel * vec4(vertexPosition, 1.0)).xyz;
    gl_Position = vd_direct_clip(
        view_pos, uAspect, uScales, uProj, uBlend, uNear, uFar);
}
```

Reflect the same plane validation in your renderer (finite `near > 0`, `far > near`). Since the projection is nonlinear, even flat surfaces curve on screen, so tessellate geometry finely enough before direct rasterization. Use `vd_projector_direct_supported` for untessellated rectilinear direct rendering and `vd_projector_direct_mapping_supported` when direct clipping a tessellated nonlinear lens; fall back to the inverse warp when both reject. `vd_projector_curvature` returns a relative hint (0 for rectilinear, higher values want denser subdivision near the camera), not a required mesh resolution. `vd_direct_clip` returns `vec4(0)` for invalid or behind vertices; test for that sentinel and discard/degenerate the primitive or substitute an off-frustum position instead of relying on uploading `w = 0`. Note that clip-space depth remains standard; only x/y are nonlinear, so depth interpolation across a tessellated triangle is still linear in clip space.

### Inverse warp fragment shader

Convert the fragment coordinates to NDC and call:

```glsl
vec3 ray = vd_screen_to_ray(ndc, uAspect, uScales, uProj, uBlend);
if (ray == vec3(0.0)) {
    // invalid/out-of-domain/seam/pole sample; handle as you choose
}
// otherwise ray is a unit camera-local ray pointing through the display sample (forward is -z)
```

---

# License

Veduta is licensed under the Mozilla Public License 2.0 (MPL-2.0). See [`LICENSE`](LICENSE).

---

<div align="center">

</> w/ <3 @ [akai_hana](https://github.com/akai-hana)

</div>
