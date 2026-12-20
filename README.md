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

The API is plain C structs and functions with no allocation or global state, so it is easy to wrap from other languages. A thin Zig binding is included.

## Features

- Rectilinear, Panini, stereographic, Mercator, and equirectangular projections.
- Lens modes:
  - `VD_LENS_OFF`: plain rectilinear.
  - `VD_LENS_AUTO`: Dynamic FOV curve (inspired by [Flex FOV](https://github.com/shaunlebron/flex-fov)), based on horizontal FOV in degrees:
    - <90: rectilinear,
    - 90-160: rectilinear to Panini blend,
    - 160-300: Panini to Mercator blend,
    - \>300: Mercator.
  - `VD_LENS_MANUAL`: any projection pair with a blend weight.
- Projector setup: `vd_projector_init` resolves a projector from a lens config, `vd_projector_create` builds one from two projections and a blend weight, and `vd_projector_auto` builds one for the dynamic FOV curve.
- `vd_projection_info_get` returns a projection's name, maximum horizontal FOV, curvature hint, and domain flags (seam, antipode singularity, poles).
- Closed-form inverse mapping (display NDC to ray, `vd_screen_to_ray`) and forward mapping (direction to display NDC, `vd_project_direction`); blended pairs use a short 2D Newton solve.
- View-space clip projection (`vd_project_clip`) for the direct vertex path.
- `vd_projector_direct_supported` reports whether a lens is safe to rasterize directly over the display:
  - the resolved projection is purely rectilinear,
  - every sampled display ray points clearly forward, and
  - the forward mapping round-trips without crossing a seam or singularity.
- GLSL 330 source snippets:
  - `vd_glsl_ray()`: inverse mapping (`vd_screen_to_ray`), plus internal inverse helpers used by forward blending.
  - `vd_glsl_direct()`: forward mapping (`vd_forward_ndc`, `vd_direct_clip`). Requires `vd_glsl_ray()` first.
- FOV helpers: `vd_hfov_to_vfov` and `vd_vfov_to_hfov` convert between horizontal and vertical FOV; `vd_projection_scale` returns a projection's scale for a given FOV. `vd_projector` stores these scales for the GLSL snippets.

## Conventions

- NDC is OpenGL style: `x` right in `[-1, 1]`, `y` up in `[-1, 1]`.
- Camera-local view space is OpenGL view space: `x` right, `y` up, `z` backward; the camera looks down `-z`.
- FOV means the display's horizontal field of view, in degrees. The vertical NDC extent follows the projector's display aspect ratio, so the same horizontal FOV maps consistently at any window shape.
- The GLSL `scales` vector is `(rectilinear, panini, stereographic, linear)`, from `vd_projector.scale`. Mercator and equirectangular share the linear scale.
- Projection enum values match the GLSL `ivec2 projections` indices: `0` rectilinear, `1` Panini, `2` stereographic, `3` Mercator, `4` equirectangular.

---

# Build

## C / CMake

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Or compile directly:

```sh
cc -std=c99 -O2 -Iinclude src/veduta.c src/veduta_glsl.c your_app.c -lm
```

Install with CMake:

```sh
cmake --install build --prefix /usr/local
```

## Zig

Run the C and Zig tests, then build the static library and its header into `zig-out/`:

```sh
zig build test
zig build
```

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

The `veduta` module bundles the C sources and exposes the translated C API as `@import("veduta").c`, plus `glslRay()` / `glslDirect()` helpers. The consuming executable needs libc (and libm on non-Windows targets, which the module requests automatically).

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
    /* ray points from the camera through that display pixel */
}

/* Forward mapping: camera-local direction -> display NDC. */
float out_x, out_y;
vd_project_direction(&proj, dir_x, dir_y, dir_z, &out_x, &out_y);

/* Direct raster path decision. */
if (vd_projector_direct_supported(&proj)) {
    /* use vd_glsl_direct() in a vertex shader */
} else {
    /* use vd_glsl_ray() in a fullscreen warp shader */
}
```

## GLSL

The snippets take explicit values, so the caller owns its uniform layout. Both are plain GLSL 330 functions with no uniforms, inputs, or outputs of their own. Prepending `#version 330` and concatenating the snippets into a shader source string is enough.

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

Since the projection is nonlinear, even flat surfaces curve on screen, so tessellate geometry finely enough before direct rasterization. `vd_projector_curvature` returns a relative hint (0 for rectilinear, higher values want denser subdivision near the camera), not a required mesh resolution.

### Inverse warp fragment shader

Convert the fragment coordinates to NDC and call:

```glsl
vec3 ray = vd_screen_to_ray(ndc, uAspect, uScales, uProj, uBlend);
```

---

# License

Veduta is licensed under the Mozilla Public License 2.0 (MPL-2.0). See [`LICENSE`](LICENSE).

---

<div align="center">

</> w/ <3 @ [akai_hana](https://github.com/akai-hana)

</div>
