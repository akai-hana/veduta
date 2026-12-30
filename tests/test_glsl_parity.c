/* SPDX-License-Identifier: MPL-2.0 */
/* Runtime GLSL parity on an OpenGL 3.3 context; exits 77 when unavailable. */

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#endif
#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#endif
#define GLFW_INCLUDE_NONE 1
#include "veduta.h"

#if defined(_WIN32)
#include <windows.h>
#endif
#include <GLFW/glfw3.h>
#if defined(__APPLE__)
#include <OpenGL/gl3.h>
#elif defined(_WIN32)
#include <GL/gl.h>
#else
#define GL_GLEXT_PROTOTYPES 1
#include <GL/gl.h>
#include <GL/glext.h>
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
/* Windows opengl32 exports only OpenGL 1.1; load the 3.3 entry points. */
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#endif
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER 0x8B31
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS 0x8B82
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#endif
#ifndef GL_COLOR_ATTACHMENT0
#define GL_COLOR_ATTACHMENT0 0x8CE0
#endif
#ifndef GL_FRAMEBUFFER_COMPLETE
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif
#ifndef GL_RGBA32F
#define GL_RGBA32F 0x8814
#endif

#define VD_GL_FUNCTIONS(X)                                                    \
    X(GLuint, glCreateShader, (GLenum type))                                  \
    X(void, glShaderSource,                                                   \
      (GLuint shader, GLsizei count, const char *const *string,               \
       const GLint *length))                                                  \
    X(void, glCompileShader, (GLuint shader))                                 \
    X(void, glGetShaderiv, (GLuint shader, GLenum pname, GLint *params))      \
    X(void, glGetShaderInfoLog,                                               \
      (GLuint shader, GLsizei bufSize, GLsizei *length, char *infoLog))       \
    X(void, glDeleteShader, (GLuint shader))                                  \
    X(GLuint, glCreateProgram, (void))                                        \
    X(void, glAttachShader, (GLuint program, GLuint shader))                  \
    X(void, glLinkProgram, (GLuint program))                                  \
    X(void, glGetProgramiv, (GLuint program, GLenum pname, GLint *params))    \
    X(void, glGetProgramInfoLog,                                              \
      (GLuint program, GLsizei bufSize, GLsizei *length, char *infoLog))      \
    X(void, glDeleteProgram, (GLuint program))                                \
    X(void, glUseProgram, (GLuint program))                                   \
    X(GLint, glGetUniformLocation, (GLuint program, const char *name))        \
    X(void, glUniform1i, (GLint location, GLint v0))                          \
    X(void, glUniform1f, (GLint location, GLfloat v0))                        \
    X(void, glUniform2f, (GLint location, GLfloat v0, GLfloat v1))            \
    X(void, glUniform3f,                                                      \
      (GLint location, GLfloat v0, GLfloat v1, GLfloat v2))                   \
    X(void, glUniform4f,                                                      \
      (GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3))       \
    X(void, glUniform2i, (GLint location, GLint v0, GLint v1))                \
    X(void, glGenFramebuffers, (GLsizei n, GLuint *framebuffers))             \
    X(void, glBindFramebuffer, (GLenum target, GLuint framebuffer))           \
    X(void, glFramebufferTexture2D,                                           \
      (GLenum target, GLenum attachment, GLenum textarget,                    \
       GLuint texture, GLint level))                                          \
    X(GLenum, glCheckFramebufferStatus, (GLenum target))                      \
    X(void, glGenVertexArrays, (GLsizei n, GLuint *arrays))                   \
    X(void, glBindVertexArray, (GLuint array))

#define VD_GL_DECLARE(ret, name, params)                                      \
    typedef ret(APIENTRY *vd_##name##_fn) params;                             \
    static vd_##name##_fn p_##name;
VD_GL_FUNCTIONS(VD_GL_DECLARE)
#undef VD_GL_DECLARE

#define glCreateShader p_glCreateShader
#define glShaderSource p_glShaderSource
#define glCompileShader p_glCompileShader
#define glGetShaderiv p_glGetShaderiv
#define glGetShaderInfoLog p_glGetShaderInfoLog
#define glDeleteShader p_glDeleteShader
#define glCreateProgram p_glCreateProgram
#define glAttachShader p_glAttachShader
#define glLinkProgram p_glLinkProgram
#define glGetProgramiv p_glGetProgramiv
#define glGetProgramInfoLog p_glGetProgramInfoLog
#define glDeleteProgram p_glDeleteProgram
#define glUseProgram p_glUseProgram
#define glGetUniformLocation p_glGetUniformLocation
#define glUniform1i p_glUniform1i
#define glUniform1f p_glUniform1f
#define glUniform2f p_glUniform2f
#define glUniform3f p_glUniform3f
#define glUniform4f p_glUniform4f
#define glUniform2i p_glUniform2i
#define glGenFramebuffers p_glGenFramebuffers
#define glBindFramebuffer p_glBindFramebuffer
#define glFramebufferTexture2D p_glFramebufferTexture2D
#define glCheckFramebufferStatus p_glCheckFramebufferStatus
#define glGenVertexArrays p_glGenVertexArrays
#define glBindVertexArray p_glBindVertexArray

static int load_gl(void)
{
#define VD_GL_LOAD(ret, name, params)                                         \
    p_##name = (vd_##name##_fn)glfwGetProcAddress(#name);                     \
    if (p_##name == NULL) {                                                   \
        fprintf(stderr, "missing OpenGL entry point: %s\n", #name);           \
        return 0;                                                             \
    }
    VD_GL_FUNCTIONS(VD_GL_LOAD)
#undef VD_GL_LOAD
    return 1;
}
#endif

static int failures = 0;

static void check_close_vec4(const char *label, const float expected[4],
                             const float actual[4])
{
    for (int i = 0; i < 4; i++) {
        double tol = 2e-3 * (1.0 + fabs((double)expected[i]));
        if (!isfinite(actual[i]) || fabs((double)actual[i] - expected[i]) > tol) {
            fprintf(stderr,
                    "FAIL %s component %d: C=%.9g GLSL=%.9g tol=%.3g\n",
                    label, i, expected[i], actual[i], tol);
            failures++;
            return;
        }
    }
}

static GLuint compile_shader(GLenum type, const char *source)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096];
        GLsizei len = 0;
        glGetShaderInfoLog(shader, (GLsizei)sizeof(log), &len, log);
        log[len < (GLsizei)sizeof(log) - 1 ? len : (GLsizei)sizeof(log) - 1] = '\0';
        fprintf(stderr, "GLSL compile error:\n%s\n", log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

static GLuint make_program(void)
{
    static const char *const vertex_source =
        "#version 330 core\n"
        "void main() {\n"
        "    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
        "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
        "}\n";
    static const char *const prefix = "#version 330 core\n";
    static const char *const suffix =
        "\n"
        "uniform int uMode;\n"
        "uniform vec2 uNdc;\n"
        "uniform vec3 uDir;\n"
        "uniform vec3 uViewPos;\n"
        "uniform float uAspect;\n"
        "uniform float uScaleA;\n"
        "uniform float uScaleB;\n"
        "uniform ivec2 uProj;\n"
        "uniform float uBlend;\n"
        "uniform float uNear;\n"
        "uniform float uFar;\n"
        "uniform int uDepthRange;\n"
        "out vec4 fragColor;\n"
        "void main() {\n"
        "    vdProjectorUniforms u = vdProjectorUniforms(\n"
        "        uAspect, uScaleA, uScaleB, uProj.x, uProj.y, uBlend);\n"
        "    if (uMode == 0) {\n"
        "        vec3 ray = vd_screen_to_ray(uNdc, u);\n"
        "        fragColor = vec4(ray, 0.0);\n"
        "    } else if (uMode == 1) {\n"
        "        vec2 ndc = vd_forward_ndc(uDir, u);\n"
        "        fragColor = vec4(ndc, 0.0, 0.0);\n"
        "    } else if (uMode == 2) {\n"
        "        fragColor = vd_direct_clip(uViewPos, u, uNear, uFar);\n"
        "    } else if (uMode == 3) {\n"
        "        vec3 ray;\n"
        "        bool ok = vd_screen_to_ray_checked(uNdc, u, ray);\n"
        "        fragColor = vec4(ok ? ray : vec3(0.0), 0.0);\n"
        "    } else if (uMode == 4) {\n"
        "        vec2 ndc;\n"
        "        bool ok = vd_forward_ndc_checked(uDir, u, ndc);\n"
        "        fragColor = vec4(ok ? ndc : vec2(0.0), 0.0, 0.0);\n"
        "    } else if (uMode == 5) {\n"
        "        vec4 clip;\n"
        "        bool ok = vd_direct_clip_checked(\n"
        "            uViewPos, u, uNear, uFar, clip);\n"
        "        fragColor = ok ? clip : vec4(0.0);\n"
        "    } else if (uMode == 6) {\n"
        "        fragColor = vd_direct_clip_range(\n"
        "            uViewPos, u, uNear, uFar, uDepthRange);\n"
        "    } else if (uMode == 7) {\n"
        "        vec4 clip;\n"
        "        bool ok = vd_direct_clip_range_checked(\n"
        "            uViewPos, u, uNear, uFar, uDepthRange, clip);\n"
        "        fragColor = ok ? clip : vec4(0.0);\n"
        "    } else {\n"
        "        float clip_z = 0.0, ndc_z = 0.0;\n"
        "        bool ok1 = vd_depth_to_clip_z(\n"
        "            uDepthRange, -uViewPos.z, uNear, uFar, clip_z);\n"
        "        bool ok2 = vd_depth_to_ndc_z(\n"
        "            uDepthRange, -uViewPos.z, uNear, uFar, ndc_z);\n"
        "        fragColor = vec4(ok1 ? clip_z : 0.0,\n"
        "                         ok2 ? ndc_z : 0.0,\n"
        "                         (ok1 && ok2) ? 1.0 : 0.0, 0.0);\n"
        "    }\n"
        "}\n";

    const char *ray = vd_glsl_ray();
    const char *direct = vd_glsl_direct();
    size_t len = strlen(prefix) + strlen(ray) + 1 + strlen(direct) +
                 strlen(suffix) + 1;
    char *fragment_source = malloc(len);
    if (fragment_source == NULL) return 0;

    size_t pos = 0;
    memcpy(fragment_source + pos, prefix, strlen(prefix));
    pos += strlen(prefix);
    memcpy(fragment_source + pos, ray, strlen(ray));
    pos += strlen(ray);
    fragment_source[pos++] = '\n';
    memcpy(fragment_source + pos, direct, strlen(direct));
    pos += strlen(direct);
    memcpy(fragment_source + pos, suffix, strlen(suffix) + 1);

    GLuint vs = compile_shader(GL_VERTEX_SHADER, vertex_source);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fragment_source);
    free(fragment_source);
    if (vs == 0 || fs == 0) {
        if (vs != 0) glDeleteShader(vs);
        if (fs != 0) glDeleteShader(fs);
        return 0;
    }

    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096];
        GLsizei len_log = 0;
        glGetProgramInfoLog(program, (GLsizei)sizeof(log), &len_log, log);
        log[len_log < (GLsizei)sizeof(log) - 1 ? len_log
                                               : (GLsizei)sizeof(log) - 1] = '\0';
        fprintf(stderr, "GLSL link error:\n%s\n", log);
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

typedef struct Renderer {
    GLuint program;
    GLuint framebuffer;
    GLuint texture;
    GLuint vao;
    GLint mode;
    GLint ndc;
    GLint dir;
    GLint view_pos;
    GLint aspect;
    GLint scale_a;
    GLint scale_b;
    GLint proj;
    GLint blend;
    GLint near_plane;
    GLint far_plane;
    GLint depth_range;
    int checked;
} Renderer;

static int renderer_init(Renderer *r)
{
    memset(r, 0, sizeof(*r));
    r->program = make_program();
    if (r->program == 0) return 0;

    r->mode = glGetUniformLocation(r->program, "uMode");
    r->ndc = glGetUniformLocation(r->program, "uNdc");
    r->dir = glGetUniformLocation(r->program, "uDir");
    r->view_pos = glGetUniformLocation(r->program, "uViewPos");
    r->aspect = glGetUniformLocation(r->program, "uAspect");
    r->scale_a = glGetUniformLocation(r->program, "uScaleA");
    r->scale_b = glGetUniformLocation(r->program, "uScaleB");
    r->proj = glGetUniformLocation(r->program, "uProj");
    r->blend = glGetUniformLocation(r->program, "uBlend");
    r->near_plane = glGetUniformLocation(r->program, "uNear");
    r->far_plane = glGetUniformLocation(r->program, "uFar");
    r->depth_range = glGetUniformLocation(r->program, "uDepthRange");
    if (r->mode < 0 || r->ndc < 0 || r->dir < 0 || r->view_pos < 0 ||
        r->aspect < 0 || r->scale_a < 0 || r->scale_b < 0 ||
        r->proj < 0 || r->blend < 0 ||
        r->near_plane < 0 || r->far_plane < 0 || r->depth_range < 0) {
        fprintf(stderr, "missing GLSL uniform location\n");
        return 0;
    }

    glGenFramebuffers(1, &r->framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, r->framebuffer);
    glGenTextures(1, &r->texture);
    glBindTexture(GL_TEXTURE_2D, r->texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 1, 1, 0,
                 GL_RGBA, GL_FLOAT, NULL);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, r->texture, 0);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "RGBA32F framebuffer incomplete\n");
        return 0;
    }

    glGenVertexArrays(1, &r->vao);
    glBindVertexArray(r->vao);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_DITHER);
    glViewport(0, 0, 1, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glUseProgram(r->program);
    return 1;
}

static void renderer_upload_uniforms(
    const Renderer *r,
    const vd_projection_uniforms *u)
{
    glUseProgram(r->program);
    glUniform1f(r->aspect, u->aspect);
    glUniform1f(r->scale_a, u->scale_a);
    glUniform1f(r->scale_b, u->scale_b);
    glUniform2i(r->proj, (GLint)u->projection_a, (GLint)u->projection_b);
    glUniform1f(r->blend, u->blend);
}

static void renderer_upload_lens(const Renderer *r, const vd_projector *p)
{
    vd_projection_uniforms u;
    if (vd_projector_uniforms(p, &u) != VD_OK) {
        fprintf(stderr, "failed to build uniforms for valid projector\n");
        failures++;
        return;
    }
    renderer_upload_uniforms(r, &u);
}

static void renderer_upload_raw(const Renderer *r, const vd_projector *p)
{
    vd_projection_uniforms u;
    u.aspect = p->aspect;
    u.scale_a = p->scale_a;
    u.scale_b = p->scale_b;
    u.projection_a = (int)p->projection_a;
    u.projection_b = (int)p->projection_b;
    u.blend = p->blend;
    renderer_upload_uniforms(r, &u);
}

static void renderer_read(float out[4])
{
    glFinish();
    glReadPixels(0, 0, 1, 1, GL_RGBA, GL_FLOAT, out);
    glFinish();
}

static void check_inverse(const Renderer *r, const vd_projector *p,
                          float ndc_x, float ndc_y, const char *label)
{
    float expected_ray[3];
    if (r->checked) {
        vd_screen_to_ray_checked(p, ndc_x, ndc_y, expected_ray);
    } else {
        vd_screen_to_ray(p, ndc_x, ndc_y, expected_ray);
    }
    float expected[4] = {
        expected_ray[0], expected_ray[1], expected_ray[2], 0.0f
    };

    glUniform1i(r->mode, r->checked ? 3 : 0);
    glUniform2f(r->ndc, ndc_x, ndc_y);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    float actual[4];
    renderer_read(actual);
    check_close_vec4(label, expected, actual);
}

static void check_forward(const Renderer *r, const vd_projector *p,
                          const float dir[3], const char *label)
{
    float out_x = 0.0f, out_y = 0.0f;
    if (r->checked) {
        vd_project_direction_checked(p, dir[0], dir[1], dir[2], &out_x, &out_y);
    } else {
        vd_project_direction(p, dir[0], dir[1], dir[2], &out_x, &out_y);
    }
    float expected[4] = { out_x, out_y, 0.0f, 0.0f };

    glUniform1i(r->mode, r->checked ? 4 : 1);
    glUniform3f(r->dir, dir[0], dir[1], dir[2]);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    float actual[4];
    renderer_read(actual);
    check_close_vec4(label, expected, actual);
}

static void check_clip(const Renderer *r, const vd_projector *p,
                       const float pos[3], float near_plane, float far_plane,
                       const char *label)
{
    float expected[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (r->checked) {
        vd_project_clip_checked(p, pos[0], pos[1], pos[2],
                                near_plane, far_plane, expected);
    } else {
        vd_project_clip(p, pos[0], pos[1], pos[2],
                        near_plane, far_plane, expected);
    }

    glUniform1i(r->mode, r->checked ? 5 : 2);
    glUniform3f(r->view_pos, pos[0], pos[1], pos[2]);
    glUniform1f(r->near_plane, near_plane);
    glUniform1f(r->far_plane, far_plane);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    float actual[4];
    renderer_read(actual);
    check_close_vec4(label, expected, actual);
}

static void check_clip_range(const Renderer *r, const vd_projector *p,
                             const float pos[3], float near_plane,
                             float far_plane, vd_depth_range depth_range,
                             const char *label)
{
    float expected[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (r->checked) {
        vd_project_clip_range_checked(p, pos[0], pos[1], pos[2],
                                      near_plane, far_plane, depth_range,
                                      expected);
    } else {
        vd_project_clip_range(p, pos[0], pos[1], pos[2],
                              near_plane, far_plane, depth_range, expected);
    }

    glUniform1i(r->mode, r->checked ? 7 : 6);
    glUniform3f(r->view_pos, pos[0], pos[1], pos[2]);
    glUniform1f(r->near_plane, near_plane);
    glUniform1f(r->far_plane, far_plane);
    glUniform1i(r->depth_range, (GLint)depth_range);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    float actual[4];
    renderer_read(actual);
    check_close_vec4(label, expected, actual);
}

static void check_depth_helper(const Renderer *r, float depth,
                               float near_plane, float far_plane,
                               vd_depth_range depth_range,
                               const char *label)
{
    float clip_z = 0.0f, ndc_z = 0.0f;
    vd_status s1 = vd_depth_to_clip_z(
        depth_range, depth, near_plane, far_plane, &clip_z);
    vd_status s2 = vd_depth_to_ndc_z(
        depth_range, depth, near_plane, far_plane, &ndc_z);
    float expected[4] = {
        clip_z, ndc_z, (s1 == VD_OK && s2 == VD_OK) ? 1.0f : 0.0f, 0.0f
    };

    glUniform1i(r->mode, 8);
    glUniform3f(r->view_pos, 0.0f, 0.0f, -depth);
    glUniform1f(r->near_plane, near_plane);
    glUniform1f(r->far_plane, far_plane);
    glUniform1i(r->depth_range, (GLint)depth_range);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    float actual[4];
    renderer_read(actual);
    check_close_vec4(label, expected, actual);
}

static void run_depth_cases(const Renderer *r)
{
    const float depths[] = { 0.1f, 0.5f, 1.0f, 10.0f, 100.0f, 0.0f,
                             -1.0f, NAN, INFINITY };
    const struct {
        float near_plane;
        float far_plane;
    } planes[] = {
        { 0.1f, 100.0f }, { 1.0f, 10.0f }, { 0.1f, 0.1f },
        { 0.1f, 0.0f }, { 0.0f, 100.0f }, { NAN, 100.0f },
        { 0.1f, INFINITY },
    };
    const vd_depth_range ranges[] = {
        VD_DEPTH_OPENGL, VD_DEPTH_ZERO_TO_ONE, (vd_depth_range)9
    };
    char label[160];
    for (size_t ri = 0; ri < sizeof(ranges) / sizeof(ranges[0]); ri++) {
        for (size_t pi = 0; pi < sizeof(planes) / sizeof(planes[0]); pi++) {
            for (size_t di = 0; di < sizeof(depths) / sizeof(depths[0]); di++) {
                snprintf(label, sizeof(label), "depth[%zu,%zu,%zu]",
                         ri, pi, di);
                check_depth_helper(r, depths[di], planes[pi].near_plane,
                                   planes[pi].far_plane, ranges[ri], label);
            }
        }
    }
}

static void run_cases(const Renderer *r, const vd_projector *p,
                      const char *name)
{
    char label[160];
    const float ndc_samples[][2] = {
        { 0.0f, 0.0f },
        { 0.35f, -0.45f },
        { -0.88f, 0.77f },
        { 1.0f, 1.0f },
        { -1.0f, -1.0f },
        { 0.0f, 1.0f },
        { 0.0f, -1.0f },
        { 1.0f, 0.0f },
        { -1.0f, 0.0f },
        { 0.0f, 1.5f },
        { 0.0f, INFINITY },
        { INFINITY, 0.0f },
        { 1e30f, 1e30f },
        { 1e-30f, -1e-30f },
        { NAN, 0.0f },
    };
    for (size_t i = 0; i < sizeof(ndc_samples) / sizeof(ndc_samples[0]); i++) {
        snprintf(label, sizeof(label), "%s screen[%zu]", name, i);
        check_inverse(r, p, ndc_samples[i][0], ndc_samples[i][1], label);
    }

    const float dir_samples[][3] = {
        { 0.0f, 0.0f, -1.0f },
        { 0.3f, 0.4f, -0.8f },
        { 0.3f, 0.4f, 0.8f },
        { 0.7f, -0.5f, 0.2f },
        { 0.0f, 0.0f, 1.0f },
        { 1.0f, 0.0f, 0.0f },
        { -1.0f, 0.0f, 0.0f },
        { 0.0f, 1.0f, 0.0f },
        { 0.0f, -1.0f, 0.0f },
        { 1.0f, 0.0f, 1.0f },
        { -1.0f, 0.0f, 1.0f },
        { 0.0f, 1e-30f, -1.0f },
        { 0.0f, 0.0f, 0.0f },
        { 1e-30f, 1e-30f, 1e-30f },
        { 1e30f, 1e30f, 1e30f },
        { NAN, 0.0f, -1.0f },
        { INFINITY, 0.0f, -1.0f },
    };
    for (size_t i = 0; i < sizeof(dir_samples) / sizeof(dir_samples[0]); i++) {
        snprintf(label, sizeof(label), "%s forward[%zu]", name, i);
        check_forward(r, p, dir_samples[i], label);
    }

    const float pos_samples[][3] = {
        { 0.0f, 0.0f, -1.0f },
        { 1.0f, 2.0f, -10.0f },
        { 0.0f, 0.0f, -0.01f },
        { 0.0f, 0.0f, 1.0f },
        { 0.0f, 0.0f, 0.0f },
        { 0.0f, 1.0f, -0.0001f },
        { 1e-30f, 0.0f, -1e-30f },
        { NAN, 0.0f, -1.0f },
        { 0.0f, INFINITY, -1.0f },
    };
    for (size_t i = 0; i < sizeof(pos_samples) / sizeof(pos_samples[0]); i++) {
        snprintf(label, sizeof(label), "%s clip[%zu]", name, i);
        check_clip(r, p, pos_samples[i], 0.1f, 100.0f, label);
    }

    const struct {
        float near_plane;
        float far_plane;
    } plane_samples[] = {
        { 0.1f, 100.0f },
        { 1.0f, 10.0f },
        { 0.0f, 100.0f },
        { -1.0f, 100.0f },
        { 100.0f, 100.0f },
        { 100.0f, 10.0f },
        { NAN, 100.0f },
        { 0.1f, NAN },
        { 0.1f, INFINITY },
    };
    const float center_pos[3] = { 0.3f, -0.2f, -5.0f };
    for (size_t i = 0; i < sizeof(plane_samples) / sizeof(plane_samples[0]); i++) {
        snprintf(label, sizeof(label), "%s planes[%zu]", name, i);
        check_clip(r, p, center_pos,
                   plane_samples[i].near_plane, plane_samples[i].far_plane,
                   label);
    }

    const vd_depth_range ranges[] = {
        VD_DEPTH_OPENGL, VD_DEPTH_ZERO_TO_ONE
    };
    for (size_t ri = 0; ri < sizeof(ranges) / sizeof(ranges[0]); ri++) {
        for (size_t i = 0; i < sizeof(pos_samples) / sizeof(pos_samples[0]); i++) {
            snprintf(label, sizeof(label), "%s range_clip[%zu,%zu]",
                     name, ri, i);
            check_clip_range(r, p, pos_samples[i], 0.1f, 100.0f,
                             ranges[ri], label);
        }
        for (size_t i = 0; i < sizeof(plane_samples) / sizeof(plane_samples[0]); i++) {
            snprintf(label, sizeof(label), "%s range_planes[%zu,%zu]",
                     name, ri, i);
            check_clip_range(r, p, center_pos,
                             plane_samples[i].near_plane,
                             plane_samples[i].far_plane,
                             ranges[ri], label);
        }
    }
}

int main(void)
{
    if (!glfwInit()) {
        fprintf(stderr, "skip: GLFW initialization unavailable\n");
        return 77;
    }
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#if defined(__APPLE__)
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    GLFWwindow *window = glfwCreateWindow(16, 16, "veduta-glsl-parity",
                                          NULL, NULL);
    if (window == NULL) {
        fprintf(stderr, "skip: OpenGL 3.3 context unavailable\n");
        glfwTerminate();
        return 77;
    }
    glfwMakeContextCurrent(window);
#if defined(_WIN32)
    if (!load_gl()) {
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }
#endif

    Renderer renderer;
    if (!renderer_init(&renderer)) {
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    run_depth_cases(&renderer);

    const float aspect = 16.0f / 9.0f;
    struct {
        const char *name;
        vd_projection a;
        vd_projection b;
        float blend;
        float hfov;
        float aspect;
    } lens_cases[] = {
        { "rect", VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, 70.0f, aspect },
        { "panini", VD_PANINI, VD_PANINI, 0.0f, 140.0f, aspect },
        { "stereo", VD_STEREOGRAPHIC, VD_STEREOGRAPHIC, 0.0f, 120.0f, 1.0f },
        { "mercator", VD_MERCATOR, VD_MERCATOR, 0.0f, 300.0f, 1.6f },
        { "equirect", VD_EQUIRECTANGULAR, VD_EQUIRECTANGULAR, 0.0f, 360.0f, 2.0f },
        { "equidistant", VD_EQUIDISTANT, VD_EQUIDISTANT, 0.0f, 140.0f, 1.6f },
        { "equisolid", VD_EQUISOLID, VD_EQUISOLID, 0.0f, 140.0f, 1.6f },
        { "equidistant_max", VD_EQUIDISTANT, VD_EQUIDISTANT, 0.0f, 360.0f, 1.0f },
        { "equisolid_max", VD_EQUISOLID, VD_EQUISOLID, 0.0f, 360.0f, 1.0f },
        { "equidistant_equisolid", VD_EQUIDISTANT, VD_EQUISOLID, 0.5f, 140.0f, 1.6f },
        { "rect_equidistant", VD_RECTILINEAR, VD_EQUIDISTANT, 0.5f, 100.0f, 1.6f },
        { "equisolid_equirect", VD_EQUISOLID, VD_EQUIRECTANGULAR, 0.5f, 140.0f, 1.6f },
        { "rect_panini", VD_RECTILINEAR, VD_PANINI, 0.5f, 100.0f, 1.6f },
        { "panini_mercator", VD_PANINI, VD_MERCATOR, 0.5f, 200.0f, 1.6f },
        { "stereo_equirect", VD_STEREOGRAPHIC, VD_EQUIRECTANGULAR, 0.6f, 90.0f, 1.0f },
        { "rect_min", VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, 1.0f, 0.001f },
        { "rect_max", VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, 178.0f, 1000.0f },
        { "panini_min", VD_PANINI, VD_PANINI, 0.0f, 1.0f, 0.001f },
        { "panini_max", VD_PANINI, VD_PANINI, 0.0f, 358.0f, 1000.0f },
        { "stereo_min", VD_STEREOGRAPHIC, VD_STEREOGRAPHIC, 0.0f, 1.0f, 0.001f },
        { "stereo_max", VD_STEREOGRAPHIC, VD_STEREOGRAPHIC, 0.0f, 358.0f, 1000.0f },
        { "mercator_min", VD_MERCATOR, VD_MERCATOR, 0.0f, 1.0f, 0.001f },
        { "mercator_max", VD_MERCATOR, VD_MERCATOR, 0.0f, 360.0f, 1000.0f },
        { "equirect_min", VD_EQUIRECTANGULAR, VD_EQUIRECTANGULAR, 0.0f, 1.0f, 0.001f },
        { "equirect_max", VD_EQUIRECTANGULAR, VD_EQUIRECTANGULAR, 0.0f, 360.0f, 1000.0f },
        { "rect_panini_reverse", VD_PANINI, VD_RECTILINEAR, 0.5f, 100.0f, 1.6f },
        { "rect_panini_quarter", VD_RECTILINEAR, VD_PANINI, 0.25f, 120.0f, aspect },
        { "rect_panini_reverse_threeq", VD_PANINI, VD_RECTILINEAR, 0.75f, 120.0f, aspect },
        { "panini_mercator_reverse", VD_MERCATOR, VD_PANINI, 0.5f, 200.0f, 1.6f },
        { "stereo_equirect_reverse", VD_EQUIRECTANGULAR, VD_STEREOGRAPHIC, 0.4f, 90.0f, 1.0f },
        { "rect_equirect", VD_RECTILINEAR, VD_EQUIRECTANGULAR, 0.5f, 90.0f, 1.5f },
        { "equirect_rect_reverse", VD_EQUIRECTANGULAR, VD_RECTILINEAR, 0.5f, 90.0f, 1.5f },
        { "mercator_equirect", VD_MERCATOR, VD_EQUIRECTANGULAR, 0.5f, 80.0f, 1.0f },
        { "wide_stereo_equirect", VD_STEREOGRAPHIC, VD_EQUIRECTANGULAR, 0.5f, 300.0f, 1.0f },
        { "wide_panini_equirect", VD_PANINI, VD_EQUIRECTANGULAR, 0.5f, 300.0f, 1.0f },
    };
    for (size_t i = 0; i < sizeof(lens_cases) / sizeof(lens_cases[0]); i++) {
        vd_projector p = vd_projector_create(
            lens_cases[i].a, lens_cases[i].b, lens_cases[i].blend,
            lens_cases[i].hfov, lens_cases[i].aspect);
        renderer_upload_lens(&renderer, &p);
        renderer.checked = 0;
        run_cases(&renderer, &p, lens_cases[i].name);
        renderer.checked = 1;
        run_cases(&renderer, &p, lens_cases[i].name);
    }

    /* Malformed values that GLSL receives directly must produce the same
     * zero sentinels as the checked C validation. */
    renderer.checked = 1;
    vd_projector bad = vd_projector_create(
        VD_RECTILINEAR, VD_PANINI, 0.5f, 100.0f, aspect);
    bad.blend = -0.5f;
    renderer_upload_raw(&renderer, &bad);
    run_cases(&renderer, &bad, "bad_blend");

    bad = vd_projector_create(
        VD_PANINI, VD_MERCATOR, 0.5f, 120.0f, aspect);
    bad.aspect = NAN;
    renderer_upload_raw(&renderer, &bad);
    run_cases(&renderer, &bad, "bad_aspect");

    bad = vd_projector_create(
        VD_STEREOGRAPHIC, VD_STEREOGRAPHIC, 0.0f, 100.0f, aspect);
    bad.scale_a = 0.0f;
    renderer_upload_raw(&renderer, &bad);
    run_cases(&renderer, &bad, "bad_scale");

    bad = vd_projector_create(
        VD_EQUIRECTANGULAR, VD_EQUIRECTANGULAR, 0.0f, 100.0f, aspect);
    bad.projection_a = (vd_projection)9;
    renderer_upload_raw(&renderer, &bad);
    run_cases(&renderer, &bad, "bad_projection");

    bad = vd_projector_create(
        VD_RECTILINEAR, VD_PANINI, 0.5f, 100.0f, aspect);
    bad.scale_b = NAN;
    renderer_upload_raw(&renderer, &bad);
    run_cases(&renderer, &bad, "bad_scale_b");

    bad = vd_projector_create(
        VD_PANINI, VD_MERCATOR, 0.5f, 120.0f, aspect);
    {
        vd_projection swap = bad.projection_a;
        bad.projection_a = bad.projection_b;
        bad.projection_b = swap;
        bad.blend = 1.0f - bad.blend;
    }
    renderer_upload_raw(&renderer, &bad);
    run_cases(&renderer, &bad, "bad_order");

    glfwMakeContextCurrent(NULL);
    glfwDestroyWindow(window);
    glfwTerminate();

    if (failures != 0) {
        fprintf(stderr, "%d GLSL parity check(s) failed\n", failures);
        return 1;
    }
    printf("GLSL runtime parity tests passed\n");
    return 0;
}
