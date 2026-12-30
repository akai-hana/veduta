# Veduta examples

- `cpu_ray.c`: minimal inverse display-to-ray mapping and CPU round trip.
- `direct_raster.c`: forward clipping with cached direct-raster support.
- `fullscreen_warp.c`: GLFW/OpenGL 3.3 fullscreen warp using the embedded
  `vd_glsl_ray()` snippet. Exits 77 when a display/OpenGL 3.3 context is not
  available.
- `consumer/`: minimal external CMake consumer using
  `find_package(veduta CONFIG REQUIRED)`.

With the top-level CMake build, examples are built by default when
`VEDUTA_BUILD_EXAMPLES=ON` (the default for top-level builds). Run:

```sh
./build/examples/veduta_example_cpu_ray
./build/examples/veduta_example_direct_raster
./build/examples/veduta_example_fullscreen_warp
```

To build the installed-package consumer against an installed prefix:

```sh
cmake -S examples/consumer -B build-consumer -DCMAKE_PREFIX_PATH=/path/to/prefix
cmake --build build-consumer
./build-consumer/consumer
```
