<div align="center">

# Veduta

###### Nonlinear camera projections for real-time graphics.

<img alt="projection examples" src="https://github.com/user-attachments/assets/2210e897-7ab8-4b5d-bbb3-17000eda88c8" />

</div>

---

Veduta is a small, dependency-free C99 library for nonlinear camera projections.
It provides CPU projection math and matching GLSL 330/ES 300/450 snippets for rectilinear,
Panini, stereographic, Mercator, equirectangular, equidistant fisheye, and
equisolid fisheye projections, with smooth blending between any two projections.

- **Stateless and allocation-free**: no heap allocation, mutable globals, OS, or
  thread dependencies. Projectors are plain copyable values.
- **Safe by construction**: constructors sanitize inputs and cache derived
  state; checked entry points reject malformed projectors; invalid inputs fail
  cleanly instead of propagating NaN or Inf.
- **Renderer-independent**: use inverse display-to-ray mapping for fullscreen
  warps, or forward mapping for direct rasterization with tessellation where
  needed.
- **Optional GLSL**: build CPU-only when shaders are not needed. GLSL snippets
  consume one snapshot struct shared with C, and C/GLSL constants come from one
  manifest.

The complete API reference, projection equations, blending/Newton algorithm,
failure contracts, and fixed limits live in the [veduta(3) manpage](man/veduta.3).
The public header carries authoritative declarations and per-symbol contracts.

## Build and install

### CMake

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DVEDUTA_WARNINGS_AS_ERRORS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix "$HOME/.local"
```

| Option | Default | Purpose |
| --- | --- | --- |
| `VEDUTA_ENABLE_GLSL` | `ON` | Embed the checked-in GLSL snippets; `OFF` builds CPU-only math with `vd_glsl_ray()` / `vd_glsl_direct()` returning `NULL`. |
| `VEDUTA_BUILD_SHARED` | `OFF` | `ON` builds and installs a shared library with explicit visibility/export annotations. |
| `VEDUTA_INSTALL_AMALGAMATION` | `OFF` | `ON` installs `single_include/veduta.h` as `veduta.h` instead of the split headers. |
| `VEDUTA_BUILD_TESTS` | top-level `ON` | Builds C tests and portable repository checks. |
| `VEDUTA_BUILD_GL_PARITY_TESTS` | `ON` | Builds the OpenGL/GLFW shader parity test when GLSL and OpenGL are available. |
| `VEDUTA_WARNINGS_AS_ERRORS` | `OFF` | Enables `-Werror` or `/WX` for project targets. |
| `VEDUTA_ENABLE_SANITIZERS` | `OFF` | Enables AddressSanitizer/UBSan with GCC/Clang. |

Install artifacts include the library, `veduta.h`, the shared
`veduta_defs.inc` manifest, `veduta(3)`, standalone shader sources under
`share/veduta/glsl/`, and relocatable CMake and pkg-config package files.
With `-DVEDUTA_INSTALL_AMALGAMATION=ON`, the self-contained single header is
installed as `veduta.h` instead and `veduta_defs.inc` is omitted. The installed
package can be consumed with:

```cmake
find_package(veduta CONFIG REQUIRED)
target_link_libraries(my_target PRIVATE veduta::veduta)
```

```sh
cc main.c $(pkg-config --cflags --libs --static veduta)
```

Use `pkg-config --libs veduta` for a shared install. The install smoke test
exercises relocated static and shared prefixes, CMake and pkg-config consumers,
and both GLSL and CPU-only modes.

The OpenGL parity test needs a display. On headless Linux:

```sh
xvfb-run -a env LIBGL_ALWAYS_SOFTWARE=1 ./build/test_glsl_parity
```

### Zig

Zig builds the same C implementation and exposes the headers, library,
manpage, and `veduta` Zig module:

```sh
zig build test
zig build
zig build -Dglsl=false
zig build -Dshared=true
zig build -Damalgamation=true
```

`-Dglsl` defaults to `true` and embeds the checked-in GLSL snippets; `-Dshared` defaults to `false`, matching CMake.
`-Damalgamation=true` installs the single-header amalgamation instead of the
split headers. `zig build` installs into `zig-out/`; for example
`python3 tests/check_zig_install.py --amalgamation ON` verifies that tree.

GLSL changes are not generated during the build. Regenerate the checked-in
embedding source after editing `glsl/*.glsl`:

```sh
python3 tools/embed_glsl.py src/veduta_glsl.c
```

## Single-header amalgamation

`single_include/veduta.h` embeds the declarations, constants, C implementation,
and checked-in GLSL strings. Copy that one file into a project and define
`VEDUTA_IMPLEMENTATION` in exactly one translation unit before including it:

```c
#define VEDUTA_IMPLEMENTATION
#include "veduta.h"

int main(void)
{
    vd_projector projector = vd_projector_auto(100.0f, 16.0f / 9.0f);
    return projector.direct_support == VD_DIRECT_NONE;
}
```

Other translation units include `veduta.h` without the macro. The amalgamation
always embeds the GLSL snippets; build CPU-only consumers against the normal
split sources or library. Regenerate it after changing the header, sources,
or GLSL snippets with:

```sh
python3 tools/amalgamate.py single_include/veduta.h
```

`python3 tests/amalgamation_test.py` checks that the generated header is current
and compiles an isolated copy with strict C99 warnings to compare its output
against the normal library build. CMake uses
`-DVEDUTA_INSTALL_AMALGAMATION=ON`; Zig uses `-Damalgamation=true`.

## Minimal C example

```c
#include <veduta.h>

int main(void)
{
    const float aspect = 16.0f / 9.0f;
    vd_projector projector = vd_projector_auto(100.0f, aspect);

    vd_projection_uniforms uniforms;
    if (vd_projector_uniforms(&projector, &uniforms) != VD_OK) {
        return 1; /* invalid projector; *out was zeroed */
    }

    float ray[3];
    if (vd_screen_to_ray(&projector, 0.25f, -0.15f, ray) != VD_OK) {
        return 1; /* failure: ray is zeroed */
    }

    vd_direct_support direct = vd_projector_direct_support(&projector);
    if (direct == VD_DIRECT_FULL) {
        /* rectilinear direct rasterization without tessellation */
    } else if (direct == VD_DIRECT_CONSTRAINED) {
        /* tessellate geometry before direct rasterization */
    } else {
        /* use inverse-ray mapping */
    }

    /* Pass `uniforms` fields to the shader created below. */
    return 0;
}
```

## Minimal GLSL example

Concatenate the strings returned by `vd_glsl_ray()` and `vd_glsl_direct()` into
a GLSL 330, GLSL ES 300 (WebGL2), or GLSL 450/Vulkan shader. The snippets
declare no uniforms; upload the fields from
`vd_projection_uniforms` yourself. The snapshot struct and all helpers are
defined by the snippets.

```glsl
#version 330 core

// Append the output of vd_glsl_ray(), then vd_glsl_direct(), here.

uniform vec2 uNdc;        // display coordinates in [-1, 1]
uniform float uAspect;    // uniforms.aspect
uniform float uScaleA;    // uniforms.scale_a
uniform float uScaleB;    // uniforms.scale_b
uniform ivec2 uProjection; // uniforms.projection_a, projection_b
uniform float uBlend;     // uniforms.blend

out vec3 fragColor;

void main()
{
    vdProjectorUniforms u = vdProjectorUniforms(
        uAspect, uScaleA, uScaleB, uProjection.x, uProjection.y, uBlend);

    vec3 ray;
    if (!vd_screen_to_ray_checked(uNdc, u, ray)) {
        // Invalid input, projector, domain, seam, or failed blend.
        fragColor = vec3(0.0);
        return;
    }

    // The sentinel wrapper vd_screen_to_ray(uNdc, u) returns vec3(0) on
    // failure; a valid unit ray is never vec3(0).
    fragColor = 0.5 * ray + 0.5;
}
```

Use `vd_forward_ndc_checked` / `vd_direct_clip_checked` when a failure must be
distinguished from a legitimate zero NDC or clip result. Clip helpers always
use right-up x/y orientation; use `vd_project_clip_range` or
`vd_direct_clip_range` to select `VD_DEPTH_OPENGL` (`[-1, 1]`) or
`VD_DEPTH_ZERO_TO_ONE` (`[0, 1]`) independently of the core mapping. Flip
y separately for y-down render targets. See [veduta(3)](man/veduta.3)
for the full blend equation, Newton limits, failure sentinels, and projection
definitions.

## Examples, benchmarks, and tests

Runnable examples live in [`examples/`](examples/):

- `cpu_ray.c`: minimal CPU inverse mapping and round trip.
- `direct_raster.c`: direct clipping with cached support classification.
- `fullscreen_warp.c`: GLFW/OpenGL 3.3 fullscreen warp using the embedded
  `vd_glsl_ray()` snippet (requires GLFW/OpenGL at build time and a display to
  run).
- `consumer/`: minimal external CMake project using `find_package(veduta)`.

Top-level CMake builds the examples and the microbenchmark harness by default
(`-DVEDUTA_BUILD_EXAMPLES=OFF` and `-DVEDUTA_BUILD_BENCHMARKS=OFF` disable
them):

```sh
./build/veduta_example_cpu_ray
./build/veduta_example_direct_raster
./build/veduta_bench
```

The test suite includes `tests/test_property.c`, a deterministic property and
malformed-input fuzz test covering extreme floats, NaN/Inf inputs, random
projector mutations, and mapping round trips.

## License

Mozilla Public License 2.0 (`MPL-2.0`). See [LICENSE](LICENSE).

MPL-2.0 is file-level copyleft: it can be linked into closed-source or
commercial applications, while changes to Veduta's own source files must be
made available under MPL-2.0. A permissive license such as zlib or MIT would
remove that small obligation and may lower adoption friction for small
graphics projects, but relicensing is an author decision because it requires
agreement from copyright holders and contributors.
