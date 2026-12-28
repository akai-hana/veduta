bool vd_finite(float x) { return !isnan(x) && !isinf(x); }
bool vd_finite3(vec3 v) {
    return vd_finite(v.x) && vd_finite(v.y) && vd_finite(v.z);
}
bool vd_scale_ok(float s) {
    return vd_finite(s) && s >= VD_INTERNAL_MIN_SCALE;
}
bool vd_proj_ok(int p) { return p >= 0 && p < VD_PROJ_COUNT; }

struct vdProjectorUniforms {
    float aspect;
    vec4 scale;
    int projection_a;
    int projection_b;
    float blend;
    float hfov_deg;
};

// Paired with the C projection descriptor scale functions.
float vd_projection_scale_for_hfov(int p, float hfov_deg) {
    if (!vd_proj_ok(p)) return -1.0;
    float max_hfov = -1.0;
    if (p == VD_PROJ_RECTILINEAR) max_hfov = VD_PROJ_MAX_HFOV_RECTILINEAR;
    else if (p == VD_PROJ_PANINI) max_hfov = VD_PROJ_MAX_HFOV_PANINI;
    else if (p == VD_PROJ_STEREOGRAPHIC)
        max_hfov = VD_PROJ_MAX_HFOV_STEREOGRAPHIC;
    else if (p == VD_PROJ_MERCATOR) max_hfov = VD_PROJ_MAX_HFOV_MERCATOR;
    else if (p == VD_PROJ_EQUIRECTANGULAR)
        max_hfov = VD_PROJ_MAX_HFOV_EQUIRECTANGULAR;
    float h = min(max(hfov_deg, VD_MIN_HFOV_DEG), VD_MAX_HFOV_DEG);
    h = min(h, max_hfov);
    float f = radians(h);
    if (p == VD_PROJ_RECTILINEAR) return tan(f * 0.5);
    if (p == VD_PROJ_PANINI) return 2.0 * tan(f * 0.25);
    if (p == VD_PROJ_STEREOGRAPHIC) return tan(f * 0.25);
    return f * 0.5;
}

float vd_projection_scale_for(int p, vec4 s) {
    if (p == VD_PROJ_RECTILINEAR) return s.x;
    if (p == VD_PROJ_PANINI) return s.y;
    if (p == VD_PROJ_STEREOGRAPHIC) return s.z;
    if (p == VD_PROJ_MERCATOR || p == VD_PROJ_EQUIRECTANGULAR) return s.w;
    return s.x;
}

bool vd_scale_matches(float actual, float expected) {
    if (!vd_scale_ok(actual) || !vd_finite(expected) ||
        expected < VD_INTERNAL_MIN_SCALE) return false;
    float tolerance = max(VD_INTERNAL_SCALE_ABS_TOL,
        VD_INTERNAL_SCALE_REL_TOL * max(1.0, abs(expected)));
    return abs(actual - expected) <= tolerance;
}

bool vd_uniforms_ok(vdProjectorUniforms u) {
    if (!vd_finite(u.aspect) ||
        u.aspect < VD_MIN_ASPECT || u.aspect > VD_MAX_ASPECT) return false;
    if (!vd_finite(u.hfov_deg) ||
        u.hfov_deg < VD_MIN_HFOV_DEG || u.hfov_deg > VD_MAX_HFOV_DEG)
        return false;
    if (!vd_finite(u.blend) || u.blend < 0.0 || u.blend > 1.0)
        return false;
    if (!vd_proj_ok(u.projection_a) || !vd_proj_ok(u.projection_b) ||
        u.projection_a > u.projection_b) return false;
    if (!vd_scale_ok(u.scale.x) || !vd_scale_ok(u.scale.y) ||
        !vd_scale_ok(u.scale.z) || !vd_scale_ok(u.scale.w)) return false;
    if (!vd_scale_matches(u.scale.x,
            vd_projection_scale_for_hfov(VD_PROJ_RECTILINEAR, u.hfov_deg)))
        return false;
    if (!vd_scale_matches(u.scale.y,
            vd_projection_scale_for_hfov(VD_PROJ_PANINI, u.hfov_deg)))
        return false;
    if (!vd_scale_matches(u.scale.z,
            vd_projection_scale_for_hfov(VD_PROJ_STEREOGRAPHIC, u.hfov_deg)))
        return false;
    if (!vd_scale_matches(u.scale.w,
            vd_projection_scale_for_hfov(VD_PROJ_MERCATOR, u.hfov_deg)))
        return false;
    if (!vd_scale_matches(u.scale.w,
            vd_projection_scale_for_hfov(VD_PROJ_EQUIRECTANGULAR, u.hfov_deg)))
        return false;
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
    } else return false;
    if (!vd_finite3(r)) { r = vec3(0.0); return false; }
    return true;
}

bool vd_inverse_unorm(vec2 c, vdProjectorUniforms u, out vec3 r) {
    r = vec3(0.0);
    if (u.blend <= 0.0 || u.projection_a == u.projection_b)
        return vd_inverse_component(c, u.projection_a,
            vd_projection_scale_for(u.projection_a, u.scale), r);
    if (u.blend >= 1.0)
        return vd_inverse_component(c, u.projection_b,
            vd_projection_scale_for(u.projection_b, u.scale), r);
    vec3 ra, rb;
    if (!vd_inverse_component(c, u.projection_a,
        vd_projection_scale_for(u.projection_a, u.scale), ra)) return false;
    if (!vd_inverse_component(c, u.projection_b,
        vd_projection_scale_for(u.projection_b, u.scale), rb)) return false;
    r = ra + (rb - ra) * u.blend;
    if (!vd_finite3(r)) { r = vec3(0.0); return false; }
    return true;
}

// Display NDC -> unit camera-local ray (forward is -z).
bool vd_screen_to_ray_checked(vec2 ndc, vdProjectorUniforms u, out vec3 ray) {
    ray = vec3(0.0);
    if (!vd_uniforms_ok(u)) return false;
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

// Failure returns vec3(0); valid rays are unit length so zero is unambiguous.
vec3 vd_screen_to_ray(vec2 ndc, vdProjectorUniforms u) {
    vec3 ray;
    if (!vd_screen_to_ray_checked(ndc, u, ray)) return vec3(0.0);
    return ray;
}
