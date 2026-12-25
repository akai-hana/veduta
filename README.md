<div align="center">

# Veduta
###### Nonlinear camera projections for real-time graphics.

<img alt="projection examples" src="https://github.com/user-attachments/assets/2210e897-7ab8-4b5d-bbb3-17000eda88c8" />

</div>

---

# Contents

- [Introduction](#introduction)
- [Features](#features)
- [Quick start](#quick-start)
- [Usage](#usage)
  - [C](#c)
  - [Switching lenses at runtime](#switching-lenses-at-runtime)
  - [GLSL](#glsl)
- [Installation](#installation)
  - [C / CMake](#c--cmake)
  - [Zig](#zig)
- [Reference](#reference)
- [Development](#development)
- [License](#license)

---

# Introduction

Veduta is a small, dependency-free C99 library of nonlinear camera projections for real-time graphics.

Regular perspective cameras badly stretch image edges at wide fields of view. Panini, stereographic, Mercator and equirectangular lenses keep wide views usable. A linear (rectilinear) camera is included too: use any projection alone, blend any two, or switch at runtime.

Veduta provides the math in C and matching GLSL 330 snippets; rendering is up to you.

Here, a **projection** is a mathematical mapping; a **lens** is a camera configured from one or two projections.

# Features

- Five projections, blendable in pairs.
- Automatic FOV-based lens.
- Forward and inverse mapping, on CPU and GPU.
- Direct rasterization or ray-based warp.
- Projection-aware FOV conversions.
- No heap allocation or mutable global state.
- Plain C API; optional thin binding on Zig codebases, for better ergonomics.

# Quick start

Map a display point to a ray and back:

```c
#include <stdio.h>
#include <veduta.h>

int main(void)
{
    float aspect = 16.0f / 9.0f; /* width / height */
    vd_projector proj = vd_projector_auto(120.0f, aspect);

    float ray[3];
    if (vd_screen_to_ray(&proj, 0.5f, 0.25f, ray) != VD_OK) return 1;

    float x, y;
    if (vd_project_direction(&proj, ray[0], ray[1], ray[2], &x, &y) != VD_OK) return 1;

    printf("ray (%.3f, %.3f, %.3f) -> ndc (%.3f, %.3f)\n",
           ray[0], ray[1], ray[2], x, y);
    return 0;
}
```

Save as `app.c` in a checkout, then run:

```sh
cc -std=c99 -Iinclude app.c src/veduta.c src/veduta_glsl.c -lm -o app
./app
```

---

# Usage

## C

Build a projector once per frame, then map points or choose how to draw:

```c
#include <veduta.h>

vd_lens_config lens = {
    .mode = VD_LENS_AUTO,
    .fov_deg = 120.0f,
    .projection_a = VD_RECTILINEAR,
    .projection_b = VD_RECTILINEAR,
    .blend = 0.0f,
};
vd_projector proj = vd_projector_init(&lens, aspect);

/* Display NDC -> camera-local ray. */
float ray[3];
if (vd_screen_to_ray(&proj, ndc_x, ndc_y, ray) == VD_OK) {
    /* ray: unit vector through that point */
} else {
    /* bad input or outside the map: ray zeroed */
}

/* Camera-local direction -> display NDC. */
float out_x, out_y;
vd_status status = vd_project_direction(
    &proj, dir_x, dir_y, dir_z, &out_x, &out_y);
if (status == VD_OK) {
    /* out_x, out_y are valid */
} else if (status == VD_BEHIND) {
    /* linear lens, at or behind camera: outputs zeroed */
} else {
    /* VD_INVALID: singularity or bad input, outputs zeroed */
}

/* Choose a draw path. */
if (vd_projector_direct_supported(&proj)) {
    /* direct */
} else if (vd_projector_direct_mapping_supported(&proj)) {
    /* direct, with fine tessellation */
} else {
    /* warp */
}
```

- **Direct:** project vertices with `vd_glsl_direct()`, at native resolution. Nonlinear lenses curve straight edges, so tessellate finely.
- **Warp:** trace a ray per pixel with `vd_glsl_ray()` in a fragment shader. Works even when the lens sees behind the camera.

Untessellated direct drawing is only safe with a linear lens. Both checks sample a grid across the display, so off-screen geometry can still cross a seam or singularity.

## Switching lenses at runtime

Lenses can change between frames. Games can let players pick a projection, adjust the blend or disable the effect:

```c
/* Disabled: linear camera. */
lens.mode = VD_LENS_OFF;

/* Automatic, based on FOV. */
lens.mode = VD_LENS_AUTO;

/* Halfway between linear and Panini. */
lens.mode = VD_LENS_MANUAL;
lens.projection_a = VD_RECTILINEAR;
lens.projection_b = VD_PANINI;
lens.blend = 0.5f;

/* After any change or window resize. */
proj = vd_projector_init(&lens, aspect);
```

Recheck the draw path after a change. Linear lenses cap at 178°, so consider a lower FOV limit when the effect is disabled.

## GLSL

The snippets declare no uniforms, inputs or outputs, so the layout is yours. `vd_glsl_ray()` must precede `vd_glsl_direct()`:

```c
const char *sources[] = {
    "#version 330\n",
    vd_glsl_ray(),
    vd_glsl_direct(), /* only needed for the direct path */
    my_main_source    /* your uniforms and main() */
};
glShaderSource(shader, 4, sources, NULL);
```

### Direct vertex shader

```glsl
// after #version 330 and both snippets
// matView, matModel and vertexPosition are yours to declare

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

`vd_direct_clip` returns `vec4(0)` for invalid or behind-camera vertices. Discard the primitive or move the vertex off screen, e.g. to `vec4(2.0, 2.0, 2.0, 1.0)`; don't rely on `w = 0` to clip it.

### Warp fragment shader

You provide the scene, for example as a cubemap rendered around the camera and aligned with its axes:

```glsl
// after #version 330 and vd_glsl_ray()
uniform vec4 uScales;
uniform ivec2 uProj;
uniform float uBlend;
uniform float uAspect;
uniform vec2 uResolution;   // viewport size in pixels
uniform samplerCube uScene; // your camera-aligned cubemap

out vec4 fragColor;

void main() {
    vec2 ndc = gl_FragCoord.xy / uResolution * 2.0 - 1.0;
    vec3 ray = vd_screen_to_ray(ndc, uAspect, uScales, uProj, uBlend);
    if (ray == vec3(0.0)) {
        // invalid, seam or pole
        fragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    // ray is a unit camera-local ray (forward is -z)
    fragColor = texture(uScene, ray);
}
```

---

# Installation

## C / CMake

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build --prefix /usr/local
```

Then either use CMake:

```cmake
find_package(veduta CONFIG REQUIRED)
target_link_libraries(your_app PRIVATE veduta::veduta)
```

or pkg-config:

```sh
cc app.c $(pkg-config --cflags --libs --static veduta) -o app
```

Installs the static library, header, man page, CMake package and `veduta.pc`. Alternatively, compile the sources directly, as in [Quick start](#quick-start).

## Zig

Requires Zig `0.17.1` or newer. In `build.zig.zon`:

```zig
.dependencies = .{
    .veduta = .{
        .url = "git+https://github.com/akai-hana/veduta#1.0.1",
        .hash = "<hash>",
    },
},
```

`zig fetch --save <url>` fills in the hash. Then, in `build.zig`:

```zig
const veduta_dep = b.dependency("veduta", .{
    .target = target,
    .optimize = optimize,
});
exe.root_module.addImport("veduta", veduta_dep.module("veduta"));
```

`@import("veduta").c` exposes the C API, alongside constants, `glslRay()` and `glslDirect()`. libc and libm are linked as needed.

---

# Reference

The full API is in [`veduta(3)`](man/veduta.3): `man 3 veduta` once installed, or `man ./man/veduta.3` from a checkout.

## Conventions

- NDC: OpenGL style, `x` right, `y` up, both `[-1, 1]`.
- View space: OpenGL style, `x` right, `y` up, forward `-z`.
- FOV: horizontal, in degrees.
- `aspect`: width / height, e.g. `16.0f / 9.0f`.

## Projections

| Value | Projection | Max FOV |
| --- | --- | --- |
| `0` | Rectilinear | 178 |
| `1` | Panini | 358 |
| `2` | Stereographic | 358 |
| `3` | Mercator | 360 |
| `4` | Equirectangular | 360 |

Values match GLSL's `ivec2 projections`.

## Lens modes

- `VD_LENS_OFF`: linear.
- `VD_LENS_MANUAL`: two projections and a blend weight.
- `VD_LENS_AUTO`: smooth FOV-based curve, inspired by [Flex FOV](https://github.com/shaunlebron/flex-fov):

| FOV | Projection |
| --- | --- |
| below 90 | rectilinear |
| 90 to below 160 | rectilinear to Panini |
| 160 to below 300 | Panini to Mercator |
| 300 and above | Mercator |

## Errors and limits

- Constructors sanitize inputs and always return a valid projector.
- Mapping functions return `VD_OK`, `VD_BEHIND` or `VD_INVALID`, zeroing outputs on failure.
- GLSL functions return zero vectors on failure. For `vd_forward_ndc`, zero is also screen center; use the C API to distinguish.
- Outputs must not alias inputs or each other.
- Avoid `-ffast-math` and `-Ofast`: they break NaN/Inf checks.
- With blended lenses, the iteration-limited solver in `vd_project_direction` can reject rays from `vd_screen_to_ray`. Worst on tall screens: at 9:16 in auto mode, about 10% of sampled points fail at 280° and 15% at 295°. Check the status, e.g. when placing HUD markers.

---

# Development

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

or:

```sh
zig build test
```

- CMake builds tests only when Veduta is the top-level project; override with `-DVEDUTA_BUILD_TESTS=ON/OFF`.
- `-DVEDUTA_ENABLE_SANITIZERS=ON` enables ASan and UBSan (GCC/Clang).
- Python 3 adds checks for versions, shader sync, GLSL syntax, man page and installation. GLSL syntax needs `glslangValidator` (override with `GLSLANG_VALIDATOR`).
- GLFW and OpenGL add a C/GLSL parity test in CMake. Run it headless with `xvfb-run -a`; disable with `-DVEDUTA_BUILD_GL_PARITY_TESTS=OFF`.
- CI runs CMake and Zig on Linux, macOS and Windows, with sanitizers on Linux and macOS.

After editing shaders in `glsl/`, regenerate `src/veduta_glsl.c`:

```sh
python3 tools/embed_glsl.py
```

---

# License

[Mozilla Public License 2.0](LICENSE) (MPL-2.0).

---

<div align="center">

</> w/ <3 @ [akai_hana](https://github.com/akai-hana)

</div>
