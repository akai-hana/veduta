// SPDX-License-Identifier: MPL-2.0
//! Thin Zig binding for Veduta.
//!
//! The C library is compiled as part of this module, so importing `veduta` is
//! enough; the module also requests libc and libm. The translated C API remains
//! available as `c`.

const std = @import("std");

/// Translated C API (`vd_*` functions, types, and constants).
pub const c = @import("veduta_c");

/// Projection kinds; values match the GLSL `ivec2 projections` indices.
pub const Projection = c.vd_projection;
/// Lens resolution modes.
pub const LensMode = c.vd_lens_mode;
/// Status codes returned by mapping functions.
pub const Status = c.vd_status;
/// Direct-raster support classification.
pub const DirectSupport = c.vd_direct_support;
/// Lens settings resolved by `c.vd_projector_init`.
pub const LensConfig = c.vd_lens_config;
/// Resolved projection state, cheap to copy and reuse.
pub const Projector = c.vd_projector;
/// Projection metadata from `c.vd_projection_info_get`.
pub const ProjectionInfo = c.vd_projection_info;
/// Exact shader snapshot produced by `c.vd_projector_uniforms`.
pub const ProjectionUniforms = c.vd_projection_uniforms;

/// Library version string, derived from the public header macros.
pub const version: [:0]const u8 = std.fmt.comptimePrint("{d}.{d}.{d}", .{
    c.VD_VERSION_MAJOR,
    c.VD_VERSION_MINOR,
    c.VD_VERSION_PATCH,
});
pub const version_major = c.VD_VERSION_MAJOR;
pub const version_minor = c.VD_VERSION_MINOR;
pub const version_patch = c.VD_VERSION_PATCH;

// Convenience aliases for the translated enums.
pub const rectilinear: Projection = c.VD_RECTILINEAR;
pub const panini: Projection = c.VD_PANINI;
pub const stereographic: Projection = c.VD_STEREOGRAPHIC;
pub const mercator: Projection = c.VD_MERCATOR;
pub const equirectangular: Projection = c.VD_EQUIRECTANGULAR;

pub const lens_off: LensMode = c.VD_LENS_OFF;
pub const lens_auto: LensMode = c.VD_LENS_AUTO;
pub const lens_manual: LensMode = c.VD_LENS_MANUAL;

pub const ok: Status = c.VD_OK;
pub const behind: Status = c.VD_BEHIND;
pub const invalid: Status = c.VD_INVALID;

pub const direct_none: DirectSupport = c.VD_DIRECT_NONE;
pub const direct_constrained: DirectSupport = c.VD_DIRECT_CONSTRAINED;
pub const direct_full: DirectSupport = c.VD_DIRECT_FULL;

// Projection metadata flags.
pub const info_seam = c.VD_INFO_SEAM;
pub const info_antipode = c.VD_INFO_ANTIPODE;
pub const info_poles = c.VD_INFO_POLES;

// Shared sanitization bounds and auto-curve breakpoints.
pub const min_hfov_deg = c.VD_MIN_HFOV_DEG;
pub const max_hfov_deg = c.VD_MAX_HFOV_DEG;
pub const min_vfov_deg = c.VD_MIN_VFOV_DEG;
pub const max_vfov_deg = c.VD_MAX_VFOV_DEG;
pub const min_aspect = c.VD_MIN_ASPECT;
pub const max_aspect = c.VD_MAX_ASPECT;
pub const auto_rectilinear_max_hfov = c.VD_AUTO_RECTILINEAR_MAX_HFOV;
pub const auto_panini_max_hfov = c.VD_AUTO_PANINI_MAX_HFOV;
pub const auto_mercator_max_hfov = c.VD_AUTO_MERCATOR_MAX_HFOV;

/// GLSL 330 ray-mapping snippet (`vd_screen_to_ray`, inverse helpers).
/// Returns null when the C library/module was built with `-Dglsl=false`.
pub fn glslRay() ?[:0]const u8 {
    const raw = c.vd_glsl_ray();
    if (raw == null) return null;
    return std.mem.span(raw);
}

/// GLSL 330 direct-projection snippet (`vd_forward_ndc`, `vd_direct_clip`).
/// Concatenate after `glslRay()`. Returns null in CPU-only builds.
pub fn glslDirect() ?[:0]const u8 {
    const raw = c.vd_glsl_direct();
    if (raw == null) return null;
    return std.mem.span(raw);
}
