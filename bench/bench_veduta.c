/* SPDX-License-Identifier: MPL-2.0 */
/* Microbenchmark harness for Veduta's C hot paths. */

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "veduta.h"

#include <stdio.h>
#include <stdlib.h>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <time.h>
#endif

static int iterations = 500000;
static volatile float sink = 0.0f;

static double now_seconds(void)
{
#if defined(_WIN32)
    LARGE_INTEGER counter, frequency;
    QueryPerformanceCounter(&counter);
    QueryPerformanceFrequency(&frequency);
    return (double)counter.QuadPart / (double)frequency.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
#endif
}

static void bench_validate(void)
{
    vd_projector p = vd_projector_auto(120.0f, 16.0f / 9.0f);
    float acc = 0.0f;
    for (int i = 0; i < iterations; i++) {
        acc += (float)vd_projector_validate(&p);
    }
    sink = acc;
}

static void bench_screen_to_ray(void)
{
    vd_projector p = vd_projector_auto(120.0f, 16.0f / 9.0f);
    float ray[3] = { 0.0f, 0.0f, 0.0f };
    float acc = 0.0f;
    for (int i = 0; i < iterations; i++) {
        float x = (float)(i & 255) * (1.0f / 256.0f);
        if (vd_screen_to_ray(&p, x, 0.25f, ray) == VD_OK) acc += ray[0];
    }
    sink = acc;
}

static void bench_screen_to_ray_checked(void)
{
    vd_projector p = vd_projector_auto(120.0f, 16.0f / 9.0f);
    float ray[3] = { 0.0f, 0.0f, 0.0f };
    float acc = 0.0f;
    for (int i = 0; i < iterations; i++) {
        float x = (float)(i & 255) * (1.0f / 256.0f);
        if (vd_screen_to_ray_checked(&p, x, 0.25f, ray) == VD_OK) acc += ray[0];
    }
    sink = acc;
}

static void bench_forward_rectilinear(void)
{
    vd_projector p = vd_projector_create(
        VD_RECTILINEAR, VD_RECTILINEAR, 0.0f, 90.0f, 16.0f / 9.0f);
    float acc = 0.0f;
    for (int i = 0; i < iterations; i++) {
        float x = (float)(i & 255) * (1.0f / 256.0f);
        float nx = 0.0f, ny = 0.0f;
        if (vd_project_direction(&p, x, 0.1f, -1.0f, &nx, &ny) == VD_OK) {
            acc += nx + ny;
        }
    }
    sink = acc;
}

static void bench_forward_blended(void)
{
    vd_projector p = vd_projector_create(
        VD_RECTILINEAR, VD_PANINI, 0.5f, 100.0f, 16.0f / 9.0f);
    float acc = 0.0f;
    int count = iterations / 8 > 0 ? iterations / 8 : 1;
    for (int i = 0; i < count; i++) {
        float x = (float)(i & 255) * (1.0f / 256.0f);
        float nx = 0.0f, ny = 0.0f;
        if (vd_project_direction(&p, x, 0.1f, -1.0f, &nx, &ny) == VD_OK) {
            acc += nx + ny;
        }
    }
    sink = acc;
}

static void bench_direct_support(void)
{
    vd_projector p = vd_projector_auto(120.0f, 16.0f / 9.0f);
    float acc = 0.0f;
    for (int i = 0; i < iterations; i++) {
        acc += (float)vd_projector_direct_support(&p);
    }
    sink = acc;
}

static void bench_uniforms(void)
{
    vd_projector p = vd_projector_auto(120.0f, 16.0f / 9.0f);
    vd_projection_uniforms u;
    float acc = 0.0f;
    for (int i = 0; i < iterations; i++) {
        if (vd_projector_uniforms(&p, &u) == VD_OK) acc += u.scale_a;
    }
    sink = acc;
}

static void bench_create(void)
{
    float acc = 0.0f;
    int count = iterations / 4 > 0 ? iterations / 4 : 1;
    for (int i = 0; i < count; i++) {
        float hfov = 30.0f + (float)(i & 255);
        vd_projector p = vd_projector_create(
            VD_RECTILINEAR, VD_PANINI, 0.5f, hfov, 16.0f / 9.0f);
        acc += p.scale_a;
    }
    sink = acc;
}

static void bench_auto(void)
{
    float acc = 0.0f;
    int count = iterations / 4 > 0 ? iterations / 4 : 1;
    for (int i = 0; i < count; i++) {
        float hfov = 30.0f + (float)(i & 255);
        vd_projector p = vd_projector_auto(hfov, 16.0f / 9.0f);
        acc += p.scale_a;
    }
    sink = acc;
}

static void run(const char *name, void (*fn)(void), int count)
{
    fn();
    double start = now_seconds();
    fn();
    double elapsed = now_seconds() - start;
    double ns = elapsed * 1e9 / (double)count;
    printf("%-28s %10.2f ns/op\n", name, ns);
}

int main(int argc, char **argv)
{
    if (argc > 1) {
        long value = strtol(argv[1], NULL, 10);
        if (value > 0 && value <= 100000000L) iterations = (int)value;
    }
    printf("Veduta microbenchmark (%d iterations)\n", iterations);
    run("vd_projector_validate", bench_validate, iterations);
    run("vd_screen_to_ray", bench_screen_to_ray, iterations);
    run("vd_screen_to_ray_checked", bench_screen_to_ray_checked, iterations);
    run("vd_project_direction rect", bench_forward_rectilinear, iterations);
    run("vd_project_direction blend", bench_forward_blended,
        iterations / 8 > 0 ? iterations / 8 : 1);
    run("vd_projector_direct_support", bench_direct_support, iterations);
    run("vd_projector_uniforms", bench_uniforms, iterations);
    run("vd_projector_create", bench_create,
        iterations / 4 > 0 ? iterations / 4 : 1);
    run("vd_projector_auto", bench_auto,
        iterations / 4 > 0 ? iterations / 4 : 1);
    return sink == 1234567.0f ? 1 : 0;
}
