// SPDX-License-Identifier: GPL-3.0-or-later
// Presentation only. Never change the simulation to fit a drawing.
#include "sprites.h"

static Aim preview = {.slot = -1};
static int flash_at = -100;
static V flare;
static int socket_key;
#include "grip.h"

static int load_feedback(void) {
    glow_image = sprite(0);
    ring_image = sprite(1);
    return glow_image >= 0 && ring_image >= 0;
}
static void muzzle_fx(V origin, Angles dir) {
    flash_at = ticks;
    flare = origin;
    int placed = hidden != 0;
    LOG("flash t=%d placed=%d key=%d at=%.4f,%.4f,%.4f delta=%.3f\n", ticks, placed, socket_key,
        flare.x, flare.y, flare.z, length(minus(flare, origin)));
    V v = ray(dir, 1);
    for (int i = 0; i < 5; i++) {
        V spray = unit(plus(v, scale(scatter(), .65f)));
        int life = 5 + (int)(rnd() * 6);
        emit(flare, scale(spray, 3 + 3 * rnd()), life, .14f, 0xffb24e, 1);
    }
    emit(flare, scale(v, .5f), 4 + (int)(rnd() * 4), .85f, 0xffdd71, 1);
}
static void impact_fx(V pos, V dir) {
    for (int i = 0; i < 5; i++) {
        V v = unit(minus(scatter(), scale(dir, .7f)));
        float speed = 2 + 5 * rnd();
        emit(pos, scale(v, speed), 6 + (int)(rnd() * 9), .22f, 0xffb74f, 1);
    }
    for (int i = 0; i < 3; i++)
        emit(pos, plus(scatter(), (V){0, 0, 1}), 13, .65f, 0x99948c, .48f);
    emit(pos, (V){0}, 5, 1.45f, 0xffda63, 1);
}
static void shot_light(const Shot *s) {
    int age = LIFE - s->life;
    V p = s->pos;
    if (!age)
        LOG("first t=%d id=%d pos=%.6f,%.6f,%.6f\n", ticks, s->id, p.x, p.y, p.z);
    int glow = soft(p, 1.4f, 0xffca44, .62f);
    int core = soft(p, .60f, 0xffef8a, 1);
    if (!age) {
        if (hidden) {
            attach_socket(glow);
            attach_socket(core);
        }
        return;
    }
    V step = ray(s->dir, -.066f * (age < 13 ? age / 13.f : 1));
    for (int i = 0; i < 16; i++) {
        float f = i / 16.f, blend = 1 - 1.5f * f + .5f * f * f * f;
        p = plus(p, step);
        step = scale(step, .91f);
        // Cosmetic jitter is deterministic, including across repeated draws.
        float a = ticks * 7 + i * 19 + s->id;
        V q = plus(p, (V){.034f * (float)cos(a), .034f * (float)sin(a), .034f * (float)sin(a * 7)});
        soft(q, .16f + .10f * blend, i % 3 ? 0xffdc73 : 0xffffff, (128 - 64 * blend) / 255.f);
    }
}
static void world_effects(void) {

    if (!capacity)
        return;
    for (int j = 0; j < COUNT; j++)
        if (shots[j].life)
            shot_light(&shots[j]);
    particles();
    if (hidden && ticks - flash_at < 15) {
        V tip = socket_point();
        attach_socket(soft(tip, 1.72f, 0xffc855, .7f * limit((15 - ticks + flash_at) / 9.f, 1)));
        if (ticks - flash_at < 4)
            attach_socket(soft(tip, .52f, 0xfff6cc, 1 - (ticks - flash_at) / 4.f));
        if (ticks == flash_at)
            LOG("light t=%d pos=%.6f,%.6f,%.6f\n", ticks, tip.x, tip.y, tip.z);
    }
    commit_world();
}
static void feedback(const openrac_overlay *o) {
    if (!selected || HAND != ITEM)
        return;
    float x, y;
    if (preview.slot >= 0 && b.ammo && screen(o, preview.point, &x, &y)) {
        float w = 40 * absf(.9f - length(minus(preview.point, camera)) * .013f);
        o->image(o->context, ring_image, x, y, w, w, 0, 0x0fff0fff);
    }
}
