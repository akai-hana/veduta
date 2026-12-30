#if defined(GL_ES)
precision highp float;
precision highp int;
#endif

bool vd_finite(float x) { return !isnan(x) && !isinf(x); }
bool vd_finite3(vec3 v) {
    return vd_finite(v.x) && vd_finite(v.y) && vd_finite(v.z);
}
bool vd_scale_ok(float s) {
    return vd_finite(s) && s >= VD_INTERNAL_MIN_SCALE;
}
bool vd_proj_ok(int p) { return p >= 0 && p < VD_PROJ_COUNT; }
bool vd_depth_range_ok(int depth_range) {
    return depth_range == VD_DEPTH_RANGE_OPENGL ||
           depth_range == VD_DEPTH_RANGE_ZERO_TO_ONE;
}

// Positive view depth -> clip-space z for OpenGL [-1,1] or zero-to-one [0,1].
bool vd_depth_to_clip_z(
    int depth_range,
    float depth,
    float near_plane,
    float far_plane,
    out float clip_z)
{
    clip_z = 0.0;
    if (!vd_depth_range_ok(depth_range) ||
        !vd_finite(depth) || !vd_finite(near_plane) || !vd_finite(far_plane))
        return false;
    if (!(depth > 0.0) || !(near_plane > 0.0) ||
        !(far_plane > near_plane)) return false;
    float span = far_plane - near_plane;
    if (!(span > 0.0) || !vd_finite(span)) return false;
    float f_over = far_plane / span;
    if (!vd_finite(f_over)) return false;
    float z;
    if (depth_range == VD_DEPTH_RANGE_OPENGL) {
        z = depth * (2.0 * f_over - 1.0) - 2.0 * near_plane * f_over;
    } else {
        z = depth * f_over - near_plane * f_over;
    }
    if (!vd_finite(z)) return false;
    clip_z = z;
    return true;
}

// Positive view depth -> normalized device z in [-1,1] or [0,1].
bool vd_depth_to_ndc_z(
    int depth_range,
    float depth,
    float near_plane,
    float far_plane,
    out float ndc_z)
{
    ndc_z = 0.0;
    float clip_z;
    if (!vd_depth_to_clip_z(
            depth_range, depth, near_plane, far_plane, clip_z)) return false;
    float z = clip_z / depth;
    if (!vd_finite(z)) return false;
    ndc_z = z;
    return true;
}

struct vdProjectorUniforms {
    float aspect;
    float scale_a;
    float scale_b;
    int projection_a;
    int projection_b;
    float blend;
};

bool vd_uniforms_ok(vdProjectorUniforms u) {
    if (!vd_finite(u.aspect) ||
        u.aspect < VD_MIN_ASPECT || u.aspect > VD_MAX_ASPECT) return false;
    if (!vd_finite(u.blend) || u.blend < 0.0 || u.blend > 1.0)
        return false;
    if (!vd_proj_ok(u.projection_a) || !vd_proj_ok(u.projection_b) ||
        u.projection_a > u.projection_b) return false;
    if (!vd_scale_ok(u.scale_a) || !vd_scale_ok(u.scale_b)) return false;
    return true;
}

// Forward-positive (x right, y up, z forward) unnormalized ray.
bool vd_inverse_component(vec2 c, int p, float s, out vec3 r) {
    r = vec3(0.0);
    if (!vd_scale_ok(s) || !vd_finite(c.x) || !vd_finite(c.y)) return false;
    if (p == VD_PROJ_RECTILINEAR) {
        float x = c.x * s, y = c.y * s;
        float q = 1.0 + x * x + y * y;
        if (!vd_finite(q) || q <= 0.0) return false;
        float inv = 1.0 / sqrt(q);
        r = vec3(x * inv, y * inv, inv);
    } else if (p == VD_PROJ_PANINI) {
        float x = c.x * s, y = c.y * s;
        float k = x * x * 0.25, t = 1.0 + k;
        float q = t * t + y * y;
        if (!vd_finite(k) || !vd_finite(t) || !vd_finite(q) || q <= 0.0)
            return false;
        float inv = 1.0 / sqrt(q);
        r = vec3(x * inv, y * inv, (1.0 - k) * inv);
    } else if (p == VD_PROJ_STEREOGRAPHIC) {
        float x = c.x * s, y = c.y * s;
        float r2 = x * x + y * y;
        float q = 1.0 + r2;
        if (!vd_finite(r2) || !vd_finite(q) || q <= 0.0) return false;
        float inv = 1.0 / q;
        r = vec3(2.0 * x * inv, 2.0 * y * inv, (1.0 - r2) * inv);
    } else if (p == VD_PROJ_MERCATOR) {
        float lon = c.x * s, y = c.y * s;
        if (!vd_finite(lon) || !vd_finite(y)) return false;
        float sh = sinh(y);
        float q = 1.0 + sh * sh;
        if (!vd_finite(sh) || !vd_finite(q) || q <= 0.0) return false;
        float inv = 1.0 / sqrt(q);
        r = vec3(sin(lon) * inv, sh * inv, cos(lon) * inv);
    } else if (p == VD_PROJ_EQUIRECTANGULAR) {
        float lon = c.x * s, lat = c.y * s;
        if (!vd_finite(lon) || !vd_finite(lat)) return false;
        if (abs(lon) > VD_INTERNAL_PI ||
            abs(lat) > VD_INTERNAL_HALF_PI) return false;
        float cl = cos(lat);
        r = vec3(sin(lon) * cl, sin(lat), cos(lon) * cl);
    } else if (p == VD_PROJ_EQUIDISTANT) {
        float x = c.x * s, y = c.y * s;
        float r2 = x * x + y * y;
        if (!vd_finite(r2)) return false;
        float rad = sqrt(r2);
        if (!(rad <= VD_INTERNAL_PI)) return false;
        float sinc = rad < 1e-4 ? 1.0 - r2 / 6.0 : sin(rad) / rad;
        r = vec3(x * sinc, y * sinc, cos(rad));
    } else if (p == VD_PROJ_EQUISOLID) {
        float x = c.x * s, y = c.y * s;
        float r2 = x * x + y * y;
        if (!vd_finite(r2) || r2 > 4.0) return false;
        float factor = sqrt(max(0.0, 1.0 - r2 * 0.25));
        r = vec3(x * factor, y * factor, 1.0 - r2 * 0.5);
    } else {
        return false;
    }
    if (!vd_finite3(r)) { r = vec3(0.0); return false; }
    return true;
}

bool vd_inverse_unorm(vec2 c, vdProjectorUniforms u, out vec3 r) {
    r = vec3(0.0);
    if (u.blend <= 0.0 || u.projection_a == u.projection_b)
        return vd_inverse_component(c, u.projection_a, u.scale_a, r);
    if (u.blend >= 1.0)
        return vd_inverse_component(c, u.projection_b, u.scale_b, r);
    vec3 ra, rb;
    if (!vd_inverse_component(c, u.projection_a, u.scale_a, ra)) return false;
    if (!vd_inverse_component(c, u.projection_b, u.scale_b, rb)) return false;
    r = ra + (rb - ra) * u.blend;
    if (!vd_finite3(r)) { r = vec3(0.0); return false; }
    return true;
}

// Trusted fast-path core: assumes u came from a valid projector/snapshot.
bool vd_screen_to_ray_fast(vec2 ndc, vdProjectorUniforms u, out vec3 ray) {
    ray = vec3(0.0);
    if (!vd_finite(ndc.x) || !vd_finite(ndc.y)) return false;
    float cy = ndc.y / u.aspect;
    if (!vd_finite(cy)) return false;
    vec3 r;
    if (!vd_inverse_unorm(vec2(ndc.x, cy), u, r)) return false;
    float len = length(r);
    if (!vd_finite(len) || len < VD_INTERNAL_EPS) return false;
    r /= len;
    if (!vd_finite3(r)) return false;
    ray = vec3(r.x, r.y, -r.z);
    return true;
}

// Checked path validates the snapshot before mapping.
bool vd_screen_to_ray_checked(vec2 ndc, vdProjectorUniforms u, out vec3 ray) {
    ray = vec3(0.0);
    if (!vd_uniforms_ok(u)) return false;
    return vd_screen_to_ray_fast(ndc, u, ray);
}

// Display NDC -> unit camera-local ray (forward is -z); trusted fast path.
// Failure returns vec3(0); valid rays are unit length so zero is unambiguous.
vec3 vd_screen_to_ray(vec2 ndc, vdProjectorUniforms u) {
    vec3 ray;
    if (!vd_screen_to_ray_fast(ndc, u, ray)) return vec3(0.0);
    return ray;
}
