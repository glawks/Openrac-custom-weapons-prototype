// SPDX-License-Identifier: GPL-3.0-or-later
// Fixed-step translation of the US base Blaster. See README for source pins.
// No game memory, native weapon tables or native projectile handles in this file.
// Pitch is positive up internally. An Aim point is a launch-time snapshot.
typedef struct {
    float x, y, z;
} V;
typedef struct {
    float yaw, pitch;
} Angles;
typedef struct {
    V point;
    float range;
    int slot;
    Angles probe;
} Aim;
typedef struct {
    int id, life, owner, locked, source;
    V pos, prev, goal;
    Angles dir, rate, rest;
    float damage;
    unsigned near_hit;
} Shot;
typedef struct {
    int ammo, serial, cool, frames, draw;
} Blaster;
enum { SOURCE_BLASTER = 0x424C, LIFE = 35, COUNT = 8 };
#define PI 3.141592654f
#define DT (1.f / 60.f)
#define STEP (40.f * DT)
#define CONE .15707964f
#define TEN .17453292f
static V plus(V a, V b) {
    return (V){a.x + b.x, a.y + b.y, a.z + b.z};
}
static V minus(V a, V b) {
    return (V){a.x - b.x, a.y - b.y, a.z - b.z};
}
static V scale(V v, float s) {
    return (V){s * v.x, s * v.y, s * v.z};
}
static float xy(V v) {
    return (float)sqrt(v.x * v.x + v.y * v.y);
}
static float length(V v) {
    return (float)sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}
static float wrap(float a) {
    while (a > PI)
        a -= 2 * PI;
    while (a < -PI)
        a += 2 * PI;
    return a;
}
static float absf(float a) {
    return a < 0 ? -a : a;
}
static float limit(float v, float max) {
    return v > max ? max : v < -max ? -max : v;
}
static Angles bearing(V v) {
    return (Angles){(float)atan2(v.y, v.x), (float)atan2(v.z, xy(v))};
}
static V ray(Angles a, float len) {
    float k = len * (float)cos(a.pitch);
    return (V){k * (float)cos(a.yaw), k * (float)sin(a.yaw), len * (float)sin(a.pitch)};
}
// blaster.c 140-195. Commit only after both visibility queries.
static int consider(Aim *best, V origin, V point, float radius, float slope, int slot, Aim *out) {
    V d = minus(point, origin);
    float dist = length(d);
    if (dist > best->range || dist < .0001f)
        return 0;
    Angles facing = best->probe;
    facing.pitch += slope * .5f;
    float chord = length(minus(ray(facing, dist), d));
    float err = 2 * (float)asin(limit(chord / (dist * 2), 1));
    if (err > CONE && radius > 0 && radius < dist)
        err -= (float)asin(radius / dist);
    if (err >= CONE)
        return 0;
    Angles a = bearing(d);
    *out = (Aim){
        point, dist, slot, {absf(wrap(a.yaw - facing.yaw)) < TEN ? a.yaw : facing.yaw, -a.pitch}};
    return 1;
}
// Cadence is a six-tick cooldown after a seven-sample cold start (RAC1 pad 150, shot 157).
// Represent the draw lock and release window in ticks without a native animation.
static int trigger(Blaster *b, int held) {
    if (b->cool)
        b->cool--;
    if (b->draw)
        b->draw--;
    // A press starts an animation. A quick release still completes the
    // initial firing gate. Once past the early window a release ends it.
    if (!held && (!b->frames || b->frames >= 10)) {
        b->frames = 0;
        b->cool = 0;
        return 0;
    }
    if (b->frames < 10)
        b->frames++;
    if (b->frames < 7 || b->draw || b->cool || b->ammo <= 0)
        return 0;
    b->cool = 6;
    b->ammo--;
    return ++b->serial;
}
static Shot launch(int id, int owner, V pos, Angles dir, float slope, Aim aim) {
    dir.pitch += slope * .5f;
    Angles rest = dir;
    if (aim.slot >= 0) {
        Angles want = bearing(minus(aim.point, pos));
        dir.pitch += limit(wrap(want.pitch - dir.pitch), TEN);
        rest = bearing(minus(aim.point, plus(pos, ray(dir, STEP))));
    }
    return (Shot){.id = id,
                  .life = LIFE,
                  .owner = owner,
                  .source = SOURCE_BLASTER,
                  .pos = pos,
                  .prev = pos,
                  .goal = aim.point,
                  .locked = aim.slot >= 0,
                  .dir = dir,
                  .rest = rest,
                  .damage = .25f};
}
static float turn(float a, float to, float *rate, float vmax) {
    float error = wrap(to - a), mag = absf(error);
    *rate += DT * DT * (2 * PI * limit(error / CONE, 1) - PI * (*rate));
    *rate = limit(*rate, mag < vmax ? mag : vmax);
    return wrap(a + *rate);
}
static void advance(Shot *s) {
    Angles want = s->locked ? bearing(minus(s->goal, s->pos)) : (s->life < 34 ? s->rest : s->dir);
    float cap = DT * (s->locked ? 4.712389f : 6.2831855f);
    s->dir.yaw = turn(s->dir.yaw, want.yaw, &s->rate.yaw, cap);
    s->dir.pitch = turn(s->dir.pitch, want.pitch, &s->rate.pitch, cap);
    s->prev = s->pos;
    s->pos = plus(s->pos, ray(s->dir, STEP));
    s->life--;
}
