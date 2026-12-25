# Changelog

## 1.0.0 - 2026-12-25

- First stable release of the C99 projection library, GLSL 330 snippets, and
  Zig binding.
- Rectilinear, Panini, stereographic, Mercator, and equirectangular mappings,
  plus manual and auto-curve lens blending.
- Robust input sanitization, projector validation, finite/domain checks,
  overflow-safe normalization, and explicit status/sentinel behavior across
  the C API and GLSL snippets.
- Projection-aware horizontal/vertical FOV conversions for all projections;
  legacy rectilinear helpers remain for compatibility.
- Canonical GLSL sources with generated C embedding and optional runtime
  OpenGL parity tests.
- CMake and pkg-config package exports, an installed `veduta(3)` manual page,
  Zig package metadata, and CI coverage for Linux, macOS, and Windows.
