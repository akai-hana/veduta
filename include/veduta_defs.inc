/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Veduta shared constants.
 *
 * This file is included by include/veduta.h for C and copied verbatim to
 * glsl/veduta_defs.glsl by tools/sync_defs.py for GLSL. Keep every definition
 * valid in both C and GLSL 330; do not use C-only suffixes or constructs.
 */
#ifndef VEDUTA_DEFS_INC
#define VEDUTA_DEFS_INC

/* Public input and validation bounds. */
#define VD_MIN_HFOV_DEG 1.0f
#define VD_MAX_HFOV_DEG 360.0f
#define VD_MIN_VFOV_DEG 0.001f
#define VD_MAX_VFOV_DEG 360.0f
#define VD_MIN_ASPECT 0.001f
#define VD_MAX_ASPECT 1000.0f

/* Projection IDs (shared with GLSL ivec2 values). */
#define VD_PROJ_RECTILINEAR 0
#define VD_PROJ_PANINI 1
#define VD_PROJ_STEREOGRAPHIC 2
#define VD_PROJ_MERCATOR 3
#define VD_PROJ_EQUIRECTANGULAR 4
#define VD_PROJ_EQUIDISTANT 5
#define VD_PROJ_EQUISOLID 6
#define VD_PROJ_COUNT 7

/* Clip-space normalized depth conventions (shared with GLSL). */
#define VD_DEPTH_RANGE_OPENGL 0
#define VD_DEPTH_RANGE_ZERO_TO_ONE 1
#define VD_DEPTH_RANGE_COUNT 2

/* Per-projection maximum horizontal FOV (degrees). */
#define VD_PROJ_MAX_HFOV_RECTILINEAR 178.0f
#define VD_PROJ_MAX_HFOV_PANINI 358.0f
#define VD_PROJ_MAX_HFOV_STEREOGRAPHIC 358.0f
#define VD_PROJ_MAX_HFOV_MERCATOR 360.0f
#define VD_PROJ_MAX_HFOV_EQUIRECTANGULAR 360.0f
#define VD_PROJ_MAX_HFOV_EQUIDISTANT 360.0f
#define VD_PROJ_MAX_HFOV_EQUISOLID 360.0f

/* Projection metadata hint flags. */
#define VD_INFO_SEAM 1
#define VD_INFO_ANTIPODE 2
#define VD_INFO_POLES 4

/* Auto-lens breakpoints (degrees of horizontal FOV). */
#define VD_AUTO_RECTILINEAR_MAX_HFOV 90.0f
#define VD_AUTO_PANINI_MAX_HFOV 160.0f
#define VD_AUTO_MERCATOR_MAX_HFOV 300.0f

/* Fixed implementation limits (not public tuning knobs). */
#define VD_INTERNAL_PI 3.14159265358979323846f
#define VD_INTERNAL_HALF_PI 1.57079632679489661923f
#define VD_INTERNAL_MIN_SCALE 1e-6f
#define VD_INTERNAL_EPS 1e-6f
#define VD_INTERNAL_SCALE_REL_TOL 1e-4f
#define VD_INTERNAL_SCALE_ABS_TOL 1e-5f
#define VD_INTERNAL_BLEND_NEWTON_EPS 1e-3f
#define VD_INTERNAL_BLEND_MAX_ITERATIONS 8
#define VD_INTERNAL_BLEND_BREAK_RESIDUAL 1e-7f
#define VD_INTERNAL_BLEND_FINAL_RESIDUAL 1e-3f
#define VD_INTERNAL_BLEND_DET_MIN 1e-12f
#define VD_INTERNAL_DIRECT_GRID_STEPS 8
#define VD_INTERNAL_DIRECT_MIN_FORWARD_Z 0.05f
#define VD_INTERNAL_DIRECT_ROUNDTRIP_TOL 2e-3f

#endif /* VEDUTA_DEFS_INC */
