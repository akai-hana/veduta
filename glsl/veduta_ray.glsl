bool vd_finite(float x) { return !isnan(x) && !isinf(x); }
bool vd_finite3(vec3 v) {
    return vd_finite(v.x) && vd_finite(v.y) && vd_finite(v.z);
}
bool vd_scale_ok(float s) { return vd_finite(s) && s >= 1e-6; }
bool vd_proj_ok(int p) { return p >= 0 && p < 5; }
float vd_projection_scale_for(int p, vec4 s) {
    if (p == 0) return s.x;
    if (p == 1) return s.y;
    if (p == 2) return s.z;
    if (p == 3 || p == 4) return s.w;
    return s.x;
}

// Forward-positive (x right, y up, z forward) unnormalized ray.
bool vd_inverse_component(vec2 c, int p, float s, out vec3 r) {
    r = vec3(0.0);
    if (!vd_scale_ok(s) || !vd_finite(c.x) || !vd_finite(c.y)) return false;
    if (p == 0) {
        float x = c.x * s, y = c.y * s;
        float q = 1.0 + x * x + y * y;
        if (!vd_finite(q) || q <= 0.0) return false;
        float inv = 1.0 / sqrt(q);
        r = vec3(x * inv, y * inv, inv);
    } else if (p == 1) {
        float x = c.x * s, y = c.y * s;
        float k = x * x * 0.25, t = 1.0 + k;
        float q = t * t + y * y;
        if (!vd_finite(k) || !vd_finite(t) || !vd_finite(q) || q <= 0.0)
            return false;
        float inv = 1.0 / sqrt(q);
        r = vec3(x * inv, y * inv, (1.0 - k) * inv);
    } else if (p == 2) {
        float x = c.x * s, y = c.y * s;
        float r2 = x * x + y * y;
        float q = 1.0 + r2;
        if (!vd_finite(r2) || !vd_finite(q) || q <= 0.0) return false;
        float inv = 1.0 / q;
        r = vec3(2.0 * x * inv, 2.0 * y * inv, (1.0 - r2) * inv);
    } else if (p == 3) {
        float lon = c.x * s, y = c.y * s;
        if (!vd_finite(lon) || !vd_finite(y)) return false;
        float sh = sinh(y);
        float q = 1.0 + sh * sh;
        if (!vd_finite(sh) || !vd_finite(q) || q <= 0.0) return false;
        float inv = 1.0 / sqrt(q);
        r = vec3(sin(lon) * inv, sh * inv, cos(lon) * inv);
    } else if (p == 4) {
        float lon = c.x * s, lat = c.y * s;
        if (!vd_finite(lon) || !vd_finite(lat)) return false;
        if (abs(lon) > 3.14159265358979323846 ||
            abs(lat) > 1.57079632679489661923) return false;
        float cl = cos(lat);
        r = vec3(sin(lon) * cl, sin(lat), cos(lon) * cl);
    } else return false;
    if (!vd_finite3(r)) { r = vec3(0.0); return false; }
    return true;
}

bool vd_inverse_unorm(vec2 c, vec4 scales, ivec2 proj, float blend,
                      out vec3 r) {
    r = vec3(0.0);
    if (!vd_proj_ok(proj.x) || !vd_proj_ok(proj.y) ||
        !vd_scale_ok(scales.x) || !vd_scale_ok(scales.y) ||
        !vd_scale_ok(scales.z) || !vd_scale_ok(scales.w) ||
        !vd_finite(blend) || blend < 0.0 || blend > 1.0) return false;
    if (blend <= 0.0 || proj.x == proj.y)
        return vd_inverse_component(c, proj.x,
            vd_projection_scale_for(proj.x, scales), r);
    if (blend >= 1.0)
        return vd_inverse_component(c, proj.y,
            vd_projection_scale_for(proj.y, scales), r);
    vec3 ra, rb;
    if (!vd_inverse_component(c, proj.x,
        vd_projection_scale_for(proj.x, scales), ra)) return false;
    if (!vd_inverse_component(c, proj.y,
        vd_projection_scale_for(proj.y, scales), rb)) return false;
    r = ra + (rb - ra) * blend;
    if (!vd_finite3(r)) { r = vec3(0.0); return false; }
    return true;
}

// Display NDC -> unit camera-local ray (forward is -z). Zero = invalid.
vec3 vd_screen_to_ray(vec2 ndc, float aspect, vec4 scales,
                      ivec2 projections, float blend) {
    if (!vd_finite(aspect) || aspect < 0.001 || aspect > 1000.0 ||
        !vd_finite(ndc.x) || !vd_finite(ndc.y)) return vec3(0.0);
    float cy = ndc.y / aspect;
    if (!vd_finite(cy)) return vec3(0.0);
    vec3 ray;
    if (!vd_inverse_unorm(vec2(ndc.x, cy), scales, projections, blend, ray))
        return vec3(0.0);
    float len = length(ray);
    if (!vd_finite(len) || len < 1e-6) return vec3(0.0);
    ray /= len;
    return vec3(ray.x, ray.y, -ray.z);
}
