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
/// Lens settings resolved by `c.vd_projector_init`.
pub const LensConfig = c.vd_lens_config;
/// Resolved projection state, cheap to copy and reuse.
pub const Projector = c.vd_projector;
/// Projection metadata from `c.vd_projection_info_get`.
pub const ProjectionInfo = c.vd_projection_info;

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

/// GLSL 330 ray-mapping snippet (`vd_screen_to_ray`, inverse helpers).
pub fn glslRay() [:0]const u8 {
    return std.mem.span(c.vd_glsl_ray());
}

/// GLSL 330 direct-projection snippet (`vd_forward_ndc`, `vd_direct_clip`).
/// Concatenate after `glslRay()`.
pub fn glslDirect() [:0]const u8 {
    return std.mem.span(c.vd_glsl_direct());
}
