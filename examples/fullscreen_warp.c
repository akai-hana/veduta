/* SPDX-License-Identifier: MPL-2.0 */
/* Fullscreen inverse-warp shader example using GLFW and OpenGL 3.3. */

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#endif
#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#endif
#define GLFW_INCLUDE_NONE 1
#include "veduta.h"

#include <GLFW/glfw3.h>
#if defined(__APPLE__)
#include <OpenGL/gl3.h>
#elif defined(_WIN32)
#include <windows.h>
#include <GL/gl.h>
#else
#define GL_GLEXT_PROTOTYPES 1
#include <GL/gl.h>
#include <GL/glext.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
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
    X(void, glUniform1f, (GLint location, GLfloat v0))                        \
    X(void, glUniform2f, (GLint location, GLfloat v0, GLfloat v1))            \
    X(void, glUniform2i, (GLint location, GLint v0, GLint v1))                \
    X(void, glGenVertexArrays, (GLsizei n, GLuint *arrays))                   \
    X(void, glBindVertexArray, (GLuint array))                                \
    X(void, glDrawArrays, (GLenum mode, GLint first, GLsizei count))          \
    X(void, glClearColor,                                                    \
      (GLfloat r, GLfloat g, GLfloat b, GLfloat a))                           \
    X(void, glClear, (GLbitfield mask))                                       \
    X(void, glViewport, (GLint x, GLint y, GLsizei w, GLsizei h))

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
#define glUniform1f p_glUniform1f
#define glUniform2f p_glUniform2f
#define glUniform2i p_glUniform2i
#define glGenVertexArrays p_glGenVertexArrays
#define glBindVertexArray p_glBindVertexArray
#define glDrawArrays p_glDrawArrays
#define glClearColor p_glClearColor
#define glClear p_glClear
#define glViewport p_glViewport

static int load_gl(void)
{
#define VD_GL_LOAD(ret, name, params)                                         \
    p_##name = (vd_##name##_fn)glfwGetProcAddress(#name);                     \
    if (p_##name == NULL) return 0;
    VD_GL_FUNCTIONS(VD_GL_LOAD)
#undef VD_GL_LOAD
    return 1;
}
#else
static int load_gl(void) { return 1; }
#endif

static GLuint compile(GLenum type, const char *source)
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
        fprintf(stderr, "shader compile failed:\n%s\n", log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

int main(void)
{
    if (!glfwInit()) {
        fprintf(stderr, "glfwInit failed\n");
        return 77;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow *window = glfwCreateWindow(
        960, 540, "Veduta fullscreen warp", NULL, NULL);
    if (window == NULL) {
        fprintf(stderr, "cannot create OpenGL 3.3 window\n");
        glfwTerminate();
        return 77;
    }
    glfwMakeContextCurrent(window);
    if (!load_gl()) {
        fprintf(stderr, "cannot load OpenGL functions\n");
        glfwTerminate();
        return 77;
    }

    static const char *const vertex_source =
        "#version 330 core\n"
        "void main() {\n"
        "    vec2 p = vec2(float((gl_VertexID << 1) & 2),\n"
        "                  float(gl_VertexID & 2));\n"
        "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
        "}\n";
    static const char *const fragment_suffix =
        "\n"
        "uniform float uAspect;\n"
        "uniform float uScaleA;\n"
        "uniform float uScaleB;\n"
        "uniform ivec2 uProjection;\n"
        "uniform float uBlend;\n"
        "uniform vec2 uResolution;\n"
        "out vec4 fragColor;\n"
        "void main() {\n"
        "    vdProjectorUniforms u = vdProjectorUniforms(\n"
        "        uAspect, uScaleA, uScaleB,\n"
        "        uProjection.x, uProjection.y, uBlend);\n"
        "    vec2 ndc = (gl_FragCoord.xy / uResolution) * 2.0 - 1.0;\n"
        "    vec3 ray = vd_screen_to_ray(ndc, u);\n"
        "    fragColor = vec4(0.5 * ray + 0.5, 1.0);\n"
        "}\n";

    const char *ray_snippet = vd_glsl_ray();
    if (ray_snippet == NULL) {
        fprintf(stderr, "Veduta was built without GLSL snippets\n");
        glfwTerminate();
        return 1;
    }
    const char *prefix = "#version 330 core\n";
    size_t length = strlen(prefix) + strlen(ray_snippet) +
                    strlen(fragment_suffix) + 2;
    char *fragment_source = malloc(length);
    if (fragment_source == NULL) {
        glfwTerminate();
        return 1;
    }
    snprintf(fragment_source, length, "%s%s\n%s",
             prefix, ray_snippet, fragment_suffix);

    GLuint vs = compile(GL_VERTEX_SHADER, vertex_source);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fragment_source);
    free(fragment_source);
    if (vs == 0 || fs == 0) {
        if (vs != 0) glDeleteShader(vs);
        if (fs != 0) glDeleteShader(fs);
        glfwTerminate();
        return 1;
    }
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[4096];
        GLsizei len = 0;
        glGetProgramInfoLog(program, (GLsizei)sizeof(log), &len, log);
        log[len < (GLsizei)sizeof(log) - 1 ? len : (GLsizei)sizeof(log) - 1] = '\0';
        fprintf(stderr, "program link failed:\n%s\n", log);
        glDeleteProgram(program);
        glfwTerminate();
        return 1;
    }

    vd_projector projector = vd_projector_auto(120.0f, 16.0f / 9.0f);
    vd_projection_uniforms u;
    if (vd_projector_uniforms(&projector, &u) != VD_OK) {
        glfwTerminate();
        return 1;
    }
    GLint loc_aspect = glGetUniformLocation(program, "uAspect");
    GLint loc_scale_a = glGetUniformLocation(program, "uScaleA");
    GLint loc_scale_b = glGetUniformLocation(program, "uScaleB");
    GLint loc_projection = glGetUniformLocation(program, "uProjection");
    GLint loc_blend = glGetUniformLocation(program, "uBlend");
    GLint loc_resolution = glGetUniformLocation(program, "uResolution");
    GLuint vao = 0;
    glGenVertexArrays(1, &vao);

    while (!glfwWindowShouldClose(window)) {
        int width = 1, height = 1;
        glfwGetFramebufferSize(window, &width, &height);
        glViewport(0, 0, width, height);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glUseProgram(program);
        glUniform1f(loc_aspect, u.aspect);
        glUniform1f(loc_scale_a, u.scale_a);
        glUniform1f(loc_scale_b, u.scale_b);
        glUniform2i(loc_projection, u.projection_a, u.projection_b);
        glUniform1f(loc_blend, u.blend);
        glUniform2f(loc_resolution, (float)width, (float)height);
        glBindVertexArray(vao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteProgram(program);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
