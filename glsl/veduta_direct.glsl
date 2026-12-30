#if defined(GL_ES)
precision highp float;
precision highp int;
#endif

bool vd_n3(vec3 p, out vec3 n) {
    n = vec3(0.0);
    if (!vd_finite3(p)) return false;
    float m = max(abs(p.x), max(abs(p.y), abs(p.z)));
    if (!(m > 0.0) || !vd_finite(m)) return false;
    p /= m;
    float len = length(p);
    if (!vd_finite(len) || len < VD_INTERNAL_EPS) return false;
    n = p / len;
    return true;
}

// Paired with the C projection descriptor forward functions.
bool vd_fcomp(vec3 p, int proj, float s, out vec2 c) {
    c = vec2(0.0);
    vec3 q;
    if (!vd_scale_ok(s) || !vd_n3(p, q)) return false;
    if (proj == VD_PROJ_RECTILINEAR) {
        if (!(q.z > VD_INTERNAL_EPS)) return false;
        c = vec2(q.x / q.z, q.y / q.z) / s;
    } else if (proj == VD_PROJ_PANINI) {
        float r = sqrt(q.x * q.x + q.z * q.z), den = r + q.z;
        if (!vd_finite(r) || !(den > VD_INTERNAL_EPS)) return false;
        c = vec2(2.0 * q.x / den, 2.0 * q.y / den) / s;
    } else if (proj == VD_PROJ_STEREOGRAPHIC) {
        float den = 1.0 + q.z;
        if (!(den > VD_INTERNAL_EPS)) return false;
        c = vec2(q.x / den, q.y / den) / s;
    } else if (proj == VD_PROJ_MERCATOR) {
        float r = sqrt(q.x * q.x + q.z * q.z);
        if (!vd_finite(r) || !(r > VD_INTERNAL_EPS)) return false;
        c = vec2(atan(q.x, q.z), asinh(q.y / r)) / s;
    } else if (proj == VD_PROJ_EQUIRECTANGULAR) {
        float r = sqrt(q.x * q.x + q.z * q.z);
        if (!vd_finite(r)) return false;
        r = max(r, VD_INTERNAL_EPS);
        float lon = (q.x == 0.0 && q.z == 0.0) ? 0.0 : atan(q.x, q.z);
        c = vec2(lon, atan(q.y, r)) / s;
    } else if (proj == VD_PROJ_EQUIDISTANT ||
               proj == VD_PROJ_EQUISOLID) {
        float rho = sqrt(q.x * q.x + q.y * q.y);
        if (!vd_finite(rho)) return false;
        float factor;
        if (rho <= VD_INTERNAL_EPS) {
            if (!(q.z > VD_INTERNAL_EPS)) return false;
            factor = 1.0;
        } else {
            float theta = atan(rho, q.z);
            factor = proj == VD_PROJ_EQUIDISTANT
                ? theta / rho : 2.0 * sin(theta * 0.5) / rho;
        }
        if (!vd_finite(factor)) return false;
        c = vec2(q.x * factor, q.y * factor) / s;
    } else return false;
    if (!vd_finite(c.x) || !vd_finite(c.y)) {
        c = vec2(0.0);
        return false;
    }
    return true;
}

bool vd_fblend(vec3 p, vdProjectorUniforms u, out vec2 c) {
    c = vec2(0.0);
    vec3 t;
    if (!vd_n3(p, t)) return false;
    vec3 basis_u;
    if (abs(t.z) < 0.9)
        basis_u = normalize(cross(t, vec3(0.0, 0.0, 1.0)));
    else
        basis_u = normalize(cross(t, vec3(1.0, 0.0, 0.0)));
    vec3 basis_v = cross(t, basis_u);
    if (!vd_fcomp(t, u.projection_a, u.scale_a, c)) {
        if (!vd_fcomp(t, u.projection_b, u.scale_b, c)) return false;
    }
    const float eps = VD_INTERNAL_BLEND_NEWTON_EPS;
    for (int i = 0; i < VD_INTERNAL_BLEND_MAX_ITERATIONS; i++) {
        vec3 f0;
        if (!vd_inverse_unorm(c, u, f0)) return false;
        float r0 = dot(f0, basis_u), r1 = dot(f0, basis_v);
        if (!vd_finite(r0) || !vd_finite(r1)) return false;
        if (abs(r0) + abs(r1) < VD_INTERNAL_BLEND_BREAK_RESIDUAL) break;
        vec3 fx, fy;
        if (!vd_inverse_unorm(c + vec2(eps, 0.0), u, fx)) return false;
        if (!vd_inverse_unorm(c + vec2(0.0, eps), u, fy)) return false;
        float j00 = (dot(fx, basis_u) - r0) / eps;
        float j10 = (dot(fx, basis_v) - r1) / eps;
        float j01 = (dot(fy, basis_u) - r0) / eps;
        float j11 = (dot(fy, basis_v) - r1) / eps;
        float det = j00 * j11 - j01 * j10;
        if (!vd_finite(det) || abs(det) < VD_INTERNAL_BLEND_DET_MIN)
            return false;
        vec2 d = vec2(-j11 * r0 + j01 * r1,
                      j10 * r0 - j00 * r1) / det;
        if (!vd_finite(d.x) || !vd_finite(d.y)) return false;
        float step = abs(d.x) + abs(d.y);
        if (!vd_finite(step)) return false;
        if (step > 1.0) d /= step;
        c += d;
        if (!vd_finite(c.x) || !vd_finite(c.y)) return false;
    }
    vec3 chk;
    if (!vd_inverse_unorm(c, u, chk)) return false;
    float res = abs(dot(chk, basis_u)) + abs(dot(chk, basis_v));
    if (!vd_finite(res) || res > VD_INTERNAL_BLEND_FINAL_RESIDUAL) return false;
    return true;
}

// Trusted fast-path forward core: assumes u came from a valid projector.
bool vd_fwd(vec3 p, vdProjectorUniforms u, out vec2 c) {
    c = vec2(0.0);
    if (u.blend <= 0.0 || u.projection_a == u.projection_b)
        return vd_fcomp(p, u.projection_a, u.scale_a, c);
    if (u.blend >= 1.0)
        return vd_fcomp(p, u.projection_b, u.scale_b, c);
    return vd_fblend(p, u, c);
}

bool vd_forward_ndc_fast(vec3 dir, vdProjectorUniforms u, out vec2 ndc) {
    ndc = vec2(0.0);
    if (!vd_finite3(dir)) return false;
    vec2 c;
    if (!vd_fwd(vec3(dir.x, dir.y, -dir.z), u, c)) return false;
    vec2 out_ndc = vec2(c.x, c.y * u.aspect);
    if (!vd_finite(out_ndc.x) || !vd_finite(out_ndc.y)) return false;
    ndc = out_ndc;
    return true;
}

bool vd_forward_ndc_checked(vec3 dir, vdProjectorUniforms u, out vec2 ndc) {
    ndc = vec2(0.0);
    if (!vd_uniforms_ok(u)) return false;
    return vd_forward_ndc_fast(dir, u, ndc);
}

// Failure returns vec2(0), which is also the valid optical-axis result; use
// vd_forward_ndc_checked when that distinction matters.
vec2 vd_forward_ndc(vec3 dir, vdProjectorUniforms u) {
    vec2 ndc;
    if (!vd_forward_ndc_fast(dir, u, ndc)) return vec2(0.0);
    return ndc;
}

bool vd_direct_clip_range_fast(
    vec3 view_pos,
    vdProjectorUniforms u,
    float near_plane,
    float far_plane,
    int depth_range,
    out vec4 clip)
{
    clip = vec4(0.0);
    if (!vd_depth_range_ok(depth_range) || !vd_finite3(view_pos) ||
        !vd_finite(near_plane) || !vd_finite(far_plane) ||
        !(near_plane > 0.0) || !(far_plane > near_plane)) return false;
    float depth = -view_pos.z;
    if (!(depth > 0.0)) return false;
    vec2 c;
    vec3 p = vec3(view_pos.x, view_pos.y, depth);
    if (!vd_fwd(p, u, c)) return false;
    float clip_z;
    if (!vd_depth_to_clip_z(
            depth_range, depth, near_plane, far_plane, clip_z)) return false;
    vec4 result = vec4(c.x * depth, c.y * u.aspect * depth, clip_z, depth);
    if (!vd_finite3(result.xyz) || !vd_finite(result.w)) return false;
    clip = result;
    return true;
}

bool vd_direct_clip_fast(
    vec3 view_pos,
    vdProjectorUniforms u,
    float near_plane,
    float far_plane,
    out vec4 clip)
{
    return vd_direct_clip_range_fast(
        view_pos, u, near_plane, far_plane, VD_DEPTH_RANGE_OPENGL, clip);
}

bool vd_direct_clip_range_checked(
    vec3 view_pos,
    vdProjectorUniforms u,
    float near_plane,
    float far_plane,
    int depth_range,
    out vec4 clip)
{
    clip = vec4(0.0);
    if (!vd_uniforms_ok(u)) return false;
    return vd_direct_clip_range_fast(
        view_pos, u, near_plane, far_plane, depth_range, clip);
}

bool vd_direct_clip_checked(
    vec3 view_pos,
    vdProjectorUniforms u,
    float near_plane,
    float far_plane,
    out vec4 clip)
{
    return vd_direct_clip_range_checked(
        view_pos, u, near_plane, far_plane, VD_DEPTH_RANGE_OPENGL, clip);
}

// Failure returns vec4(0); test all(equal(clip, vec4(0))) or clip.w <= 0.
vec4 vd_direct_clip_range(
    vec3 view_pos,
    vdProjectorUniforms u,
    float near_plane,
    float far_plane,
    int depth_range)
{
    vec4 clip;
    if (!vd_direct_clip_range_fast(
            view_pos, u, near_plane, far_plane, depth_range, clip))
        return vec4(0.0);
    return clip;
}

vec4 vd_direct_clip(
    vec3 view_pos,
    vdProjectorUniforms u,
    float near_plane,
    float far_plane)
{
    return vd_direct_clip_range(
        view_pos, u, near_plane, far_plane, VD_DEPTH_RANGE_OPENGL);
}
