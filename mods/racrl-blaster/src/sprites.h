// SPDX-License-Identifier: GPL-3.0-or-later
// Renderer-only helpers. Project into the host overlay's 512 x 448 coordinates.
static int glow_image = -1, ring_image = -1;
static int sprite(int ring) {
    static uint8_t pixels[96 * 96 * 4];
    for (int j = 0; j < 96; j++)
        for (int i = 0; i < 96; i++) {
            float x = (i - 47.5f) / 48, y = (j - 47.5f) / 48;
            float r = (float)sqrt(x * x + y * y), a = r < 1 ? (1 - r) * (1 - r) : 0;
            if (ring) {
                // Two concentric strokes, with three short radial tabs.
                int tab =
                    (-y > .55f && absf(x) < .115f) ||
                    (.866f * absf(x) + .5f * y > .55f && absf(.5f * absf(x) - .866f * y) < .115f);
                a = (r > .64f && r < .73f) || (tab && r < .965f)
                        ? 1
                        : (r > .50f && r < .54f ? .78f : 0);
            }
            unsigned k = (96 * j + i) * 4;
            pixels[k] = pixels[k + 1] = pixels[k + 2] = 255;
            pixels[k + 3] = (uint8_t)(255 * a);
        }
    openrac_overlay_image spec = {sizeof spec, 96, 96, pixels, OPENRAC_OVERLAY_IMAGE_SMOOTH};
    return api->overlay_image_create(self, &spec);
}
static int screen(const openrac_overlay *o, V p, float *x, float *y) {
    float point[3] = {p.x, p.y, p.z};
    return o->project(o->context, point, x, y);
}
static V placed_point(const float *w, V p) {
    return (V){w[0] * p.x + w[4] * p.y + w[8] * p.z + w[12],
               w[1] * p.x + w[5] * p.y + w[9] * p.z + w[13],
               w[2] * p.x + w[6] * p.y + w[10] * p.z + w[14]};
}
enum { PARTICLES = 112 };
typedef struct {
    V pos, vel;
    float size;
    int start, life;
    unsigned rgb;
    float opacity;
} Particle;
static Particle sparks[PARTICLES];
static unsigned cursor, seed = 41;
static float rnd(void) {
    seed = 1664525u * seed + 1013904223u;
    return (seed >> 8) / 16777216.f;
}
static V unit(V p) {
    float n = length(p);
    return n > 1e-6f ? scale(p, 1 / n) : (V){1, 0, 0};
}
static V scatter(void) {
    V p;
    p.x = rnd() * 2 - 1;
    p.y = rnd() * 2 - 1;
    p.z = rnd() * 2 - 1;
    return unit(p);
}
static void emit(V at, V velocity, int life, float size, unsigned rgb, float opacity) {
    sparks[cursor++ % PARTICLES] =
        (Particle){at, scale(velocity, DT), size, ticks, life, rgb, opacity};
}
#include "world.h"
static void particles(void) {
    for (int i = 0; i < PARTICLES; i++) {
        Particle *p = sparks + i;
        int age = ticks - p->start;
        if (age >= p->life)
            continue;
        soft(plus(p->pos, scale(p->vel, age)), p->size, p->rgb,
             p->opacity * (1 - age / (float)p->life));
    }
}
