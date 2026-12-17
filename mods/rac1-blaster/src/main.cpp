// rac1-blaster: the Blaster of the first Ratchet & Clank as a custom weapon of openrac-weapons
// (Phase 4c, docs/12-phase4c-plan.md).
//
// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 glawks
//
// This program is free software: you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation, either version 3 of
// the License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY;
// see LICENSE.
//
// Its numbers (fire rate, shot speed and life, auto-aim range) follow the Blaster's code in the
// RaC1 NTSC decomp (Lombyte, GPL-3.0: src/overlays/shared/weapons/blaster.c and blaster_shot.c),
// which is why this mod is GPL. It shares no code with RACRL's Blaster mod.
//
// openrac-weapons does everything the game must see: the borrowed item id, the hand pose, the
// model in hand, ammo, XP, levels, saves. This mod only fires: on the trigger it asks for a shot
// (`shoot`: ammo and fire rate), moves its shots itself each tick, asks the game's own collision
// what each one meets, and posts a hit (`post_hit`) to an enemy it meets, which the game counts
// as the weapon in hand's, so the kill gives the Blaster XP.
//
// Going Commando's port has no segment query and no particles for mods (0.1.0 found both
// refused), so each bolt is a prop (a small glowing mesh this mod writes into its own folder at
// load), and what a bolt meets is worked out here: the level's and the mobys' collision
// triangles near its step (collision_triangles), and each live creature as a sphere.
#include "openrac/mod.hpp"
#include "openrac-weapons/service.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

constexpr const char* kModId = "rac1-blaster";
constexpr float kPi = 3.14159265f;

openrac::Mod* g_mod = nullptr;
const orw_service_v1* g_orw = nullptr;
uint32_t g_weapon = 0;
bool g_menu = false;

void log(const std::string& line) { g_mod->info("[blaster] " + line); }

// ---- settings ----

struct Tuning {
    float damage = 0.35f;
    float speed = 40.0f;      // units a second
    float range = 23.0f;      // units
    float aim_range = 20.0f;
    float aim_cone = 30.0f;   // degrees
};
Tuning g_tuning;

void read_settings() {
    g_tuning.damage = g_mod->setting<float>("damage");
    g_tuning.speed = g_mod->setting<float>("speed");
    g_tuning.range = g_mod->setting<float>("range");
    g_tuning.aim_range = g_mod->setting<float>("aim_range");
    g_tuning.aim_cone = g_mod->setting<float>("aim_cone");
}

void apply_model_placement() {
    if (!g_orw || !g_weapon) return;
    const float offset[3] = {g_mod->setting<float>("model_x"), g_mod->setting<float>("model_y"),
                             g_mod->setting<float>("model_z")};
    const float rotation[3] = {g_mod->setting<float>("model_rot_x"), g_mod->setting<float>("model_rot_y"),
                               g_mod->setting<float>("model_rot_z")};
    g_orw->set_model_placement(g_weapon, g_mod->setting<float>("model_scale"), offset, rotation);
}

// ---- the bolt's mesh ----

namespace fs = std::filesystem;
constexpr const char* kBoltMesh = "bolt.glb";

// A small double cone along x (-0.5..0.5, radius 0.5), bright yellow, as a .glb: the bolt and
// its flashes. Made here so the mod ships no asset and needs no game data for it.
std::vector<char> make_bolt_glb() {
    const float v[6][3] = {{0.5f, 0, 0}, {-0.5f, 0, 0}, {0.1f, 0.5f, 0}, {0.1f, 0, 0.5f}, {0.1f, -0.5f, 0}, {0.1f, 0, -0.5f}};
    const std::uint16_t idx[24] = {0, 2, 3, 0, 3, 4, 0, 4, 5, 0, 5, 2, 1, 3, 2, 1, 4, 3, 1, 5, 4, 1, 2, 5};
    std::vector<char> bin(sizeof v + sizeof idx);
    std::memcpy(bin.data(), v, sizeof v);
    std::memcpy(bin.data() + sizeof v, idx, sizeof idx);
    while (bin.size() % 4) bin.push_back(0);
    char json[1400];
    std::snprintf(json, sizeof json,
                  "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0}],"
                  "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1,\"material\":0}]}],"
                  "\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorFactor\":[1.0,0.9,0.35,1.0],\"metallicFactor\":0.0},"
                  "\"emissiveFactor\":[1.0,0.85,0.3],\"doubleSided\":true}],"
                  "\"buffers\":[{\"byteLength\":%u}],"
                  "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":%u},{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":%u}],"
                  "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":6,\"type\":\"VEC3\","
                  "\"min\":[-0.5,-0.5,-0.5],\"max\":[0.5,0.5,0.5]},"
                  "{\"bufferView\":1,\"componentType\":5123,\"count\":24,\"type\":\"SCALAR\"}]}",
                  static_cast<unsigned>(bin.size()), static_cast<unsigned>(sizeof v), static_cast<unsigned>(sizeof v),
                  static_cast<unsigned>(sizeof idx));
    std::string j(json);
    while (j.size() % 4) j.push_back(' ');
    std::vector<char> glb;
    auto u32 = [&glb](std::uint32_t x) {
        for (int i = 0; i < 4; ++i) glb.push_back(static_cast<char>((x >> (8 * i)) & 0xFF));
    };
    glb.insert(glb.end(), {'g', 'l', 'T', 'F'});
    u32(2);
    u32(static_cast<std::uint32_t>(12 + 8 + j.size() + 8 + bin.size()));
    u32(static_cast<std::uint32_t>(j.size()));
    glb.insert(glb.end(), {'J', 'S', 'O', 'N'});
    glb.insert(glb.end(), j.begin(), j.end());
    u32(static_cast<std::uint32_t>(bin.size()));
    glb.insert(glb.end(), {'B', 'I', 'N', '\0'});
    glb.insert(glb.end(), bin.begin(), bin.end());
    return glb;
}

bool write_bolt_mesh(openrac::Mod& mod) {
    const std::string plugins = mod.plugins_folder();
    const fs::path own = fs::u8path(plugins) / kModId;
    if (plugins.empty() || !fs::exists(own / "openrac-mod.json")) {
        log("cannot find this mod's folder (" + plugins + "): bolts are not drawn");
        return false;
    }
    const std::vector<char> glb = make_bolt_glb();
    std::ofstream out(own / kBoltMesh, std::ios::binary | std::ios::trunc);
    out.write(glb.data(), static_cast<std::streamsize>(glb.size()));
    if (!out) log("cannot write " + (own / kBoltMesh).u8string() + ": bolts are not drawn");
    return static_cast<bool>(out);
}
bool g_mesh_ok = false;

// ---- shots ----

struct Shot {
    float pos[3];
    float vel[3];     // units a second
    float left;       // seconds to live
    float damage;
    int prop = -1;
};
struct Flash {
    float pos[3];
    float dir[3];
    int ticks;        // left
    int total;
    float size;
    int prop = -1;
};
std::vector<Shot> g_shots;
std::vector<Flash> g_flashes;
constexpr std::size_t kMaxShots = 32;
constexpr std::size_t kMaxFlashes = 12;

// Props are made per level load (they go with it), and reused.
std::vector<int> g_free_props;
std::uint32_t g_props_loads = 0xFFFFFFFFu;
bool g_logged_props = false;

// Logged once each, so a refusal does not flood the log.
bool g_logged_first_shot = false, g_logged_first_hit = false, g_logged_hit_refused = false;

float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float len3(const float a[3]) { return std::sqrt(dot3(a, a)); }
void cross3(const float a[3], const float b[3], float o[3]) {
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}

void forget_props() {
    g_free_props.clear();
    for (Shot& s : g_shots) s.prop = -1;
    for (Flash& f : g_flashes) f.prop = -1;
}

int take_prop() {
    if (!g_mesh_ok) return -1;
    const std::uint32_t loads = g_mod->play_status().loads;
    if (loads != g_props_loads) {
        g_props_loads = loads;
        forget_props();
    }
    if (!g_free_props.empty()) {
        const int id = g_free_props.back();
        g_free_props.pop_back();
        return id;
    }
    const int id = g_mod->prop_create(kBoltMesh);
    if (id < 0 && !g_logged_props) {
        g_logged_props = true;
        log("prop_create refused for the bolt mesh: shots still fly and hit, unseen");
    }
    return id;
}

void give_prop(int& id) {
    if (id < 0) return;
    g_mod->prop_hide(id, true);
    g_free_props.push_back(id);
    id = -1;
}

// Poses a bolt-mesh prop at `pos` along `dir`, `length` long and `width` wide, glowing.
void pose(int id, const float pos[3], const float dir[3], float length, float width, float alpha) {
    if (id < 0) return;
    float d[3] = {dir[0], dir[1], dir[2]};
    const float l = len3(d);
    if (l < 1e-5f) {
        d[0] = 1, d[1] = 0, d[2] = 0;
    } else {
        for (float& x : d) x /= l;
    }
    const float up[3] = {0, 0, 1};
    float u[3];
    cross3(up, d, u);
    float ul = len3(u);
    if (ul < 1e-4f) {
        const float side[3] = {0, 1, 0};
        cross3(side, d, u);
        ul = len3(u);
    }
    for (float& x : u) x /= ul;
    float w[3];
    cross3(d, u, w);
    const float m[16] = {d[0] * length, d[1] * length, d[2] * length, 0,
                         u[0] * width,  u[1] * width,  u[2] * width,  0,
                         w[0] * width,  w[1] * width,  w[2] * width,  0,
                         pos[0],        pos[1],        pos[2],        1};
    const float tint[4] = {1.0f, 0.95f, 0.5f, alpha};
    g_mod->prop_pose(id, m, tint, OPENRAC_PROP_ADD);
    g_mod->prop_hide(id, false);
}

void flash(const float at[3], const float dir[3], float size, int ticks) {
    if (g_flashes.size() >= kMaxFlashes) {
        give_prop(g_flashes.front().prop);
        g_flashes.erase(g_flashes.begin());
    }
    Flash f{};
    for (int i = 0; i < 3; ++i) {
        f.pos[i] = at[i];
        f.dir[i] = dir[i];
    }
    f.ticks = f.total = ticks;
    f.size = size;
    f.prop = take_prop();
    g_flashes.push_back(f);
}

void update_flashes() {
    std::vector<Flash> kept;
    for (Flash& f : g_flashes) {
        if (--f.ticks <= 0) {
            give_prop(f.prop);
            continue;
        }
        const float k = static_cast<float>(f.ticks) / static_cast<float>(f.total);
        pose(f.prop, f.pos, f.dir, f.size * (1.5f - 0.5f * k), f.size * (1.5f - 0.5f * k), k);
        kept.push_back(f);
    }
    g_flashes.swap(kept);
}

// What a step from `a` to `b` meets first: t in 0..1 (> 1 none), the moby slot (-1 the level's
// own faces or none) and the point.
struct Contact {
    float t = 2.0f;
    int moby = -1;
    float point[3] = {0, 0, 0};
};

// Möller-Trumbore: where the segment a + t (b - a) crosses the triangle, t in 0..1.
bool segment_triangle(const float a[3], const float ab[3], const float c[3][3], float* t_out) {
    float e1[3], e2[3], p[3], q[3], s[3];
    for (int i = 0; i < 3; ++i) {
        e1[i] = c[1][i] - c[0][i];
        e2[i] = c[2][i] - c[0][i];
        s[i] = a[i] - c[0][i];
    }
    cross3(ab, e2, p);
    const float det = dot3(e1, p);
    if (std::fabs(det) < 1e-8f) return false;
    const float inv = 1.0f / det;
    const float u = dot3(s, p) * inv;
    if (u < 0.0f || u > 1.0f) return false;
    cross3(s, e1, q);
    const float v = dot3(ab, q) * inv;
    if (v < 0.0f || u + v > 1.0f) return false;
    const float t = dot3(e2, q) * inv;
    if (t < 0.0f || t > 1.0f) return false;
    *t_out = t;
    return true;
}

Contact trace(const float a[3], const float b[3], const std::vector<openrac_moby>& creatures, int hero_slot) {
    Contact c;
    const float ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    float lo[3], hi[3];
    for (int i = 0; i < 3; ++i) {
        lo[i] = std::fmin(a[i], b[i]) - 0.25f;
        hi[i] = std::fmax(a[i], b[i]) + 0.25f;
    }
    for (const openrac_collision_triangle& tri : g_mod->collision_triangles(lo, hi, 2048)) {
        if (tri.moby >= 0 && tri.moby == hero_slot) continue;
        float t;
        if (segment_triangle(a, ab, tri.corners, &t) && t < c.t) {
            c.t = t;
            c.moby = tri.moby >= 0 ? tri.moby : -1;
        }
    }
    // Creatures as spheres (radius 0.8, centred 0.7 above their feet).
    const float ab2 = dot3(ab, ab);
    for (const openrac_moby& m : creatures) {
        const float centre[3] = {m.position[0], m.position[1], m.position[2] + 0.7f};
        const float ac[3] = {centre[0] - a[0], centre[1] - a[1], centre[2] - a[2]};
        float t = ab2 > 0.0f ? dot3(ac, ab) / ab2 : 0.0f;
        t = std::fmin(std::fmax(t, 0.0f), 1.0f);
        const float near[3] = {a[0] + ab[0] * t - centre[0], a[1] + ab[1] * t - centre[1], a[2] + ab[2] * t - centre[2]};
        if (dot3(near, near) <= 0.8f * 0.8f && t < c.t) {
            c.t = t;
            c.moby = m.slot;
        }
    }
    for (int i = 0; i < 3; ++i) c.point[i] = a[i] + ab[i] * std::fmin(c.t, 1.0f);
    return c;
}

std::vector<openrac_moby> live_creatures(int hero_slot) {
    std::vector<openrac_moby> out;
    for (const openrac_moby& m : g_mod->moby_list()) {
        if (!(m.flags & OPENRAC_MOBY_CREATURE) || (m.flags & OPENRAC_MOBY_DEAD) || m.state >= 0x80) continue;
        if (m.slot == hero_slot) continue;
        out.push_back(m);
    }
    return out;
}

// The nearest live creature in the aim cone and in sight, aimed at its middle. False for none.
bool auto_aim(const float from[3], float yaw, int hero_slot, float out_dir[3]) {
    if (g_tuning.aim_range <= 0.0f) return false;
    static const std::vector<openrac_moby> kNone;
    const float cone = std::cos(g_tuning.aim_cone * kPi / 180.0f);
    const float fwd[3] = {std::cos(yaw), std::sin(yaw), 0.0f};
    float best = 0.0f;
    bool found = false;
    for (const openrac_moby& m : live_creatures(hero_slot)) {
        const float to[3] = {m.position[0], m.position[1], m.position[2] + 0.5f};
        float d[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
        const float dist = len3(d);
        if (dist < 0.5f || dist > g_tuning.aim_range) continue;
        const float flat[3] = {d[0], d[1], 0.0f};
        const float flat_len = len3(flat);
        if (flat_len < 0.01f || dot3(flat, fwd) / flat_len < cone) continue;
        // A wall in between (a face of the level's, not the target's own): not in sight.
        const Contact wall = trace(from, to, kNone, hero_slot);
        if (wall.t < 0.95f && wall.moby != m.slot) continue;
        const float score = dist * (2.0f - dot3(flat, fwd) / flat_len);
        if (!found || score < best) {
            best = score;
            found = true;
            for (int i = 0; i < 3; ++i) out_dir[i] = d[i] / dist;
        }
    }
    return found;
}

void fire(const orw_trigger& t) {
    openrac_pose hero{};
    hero.size = sizeof hero;
    if (!g_mod->hero_pose(hero)) return;
    const int hero_slot = g_mod->figure_slot(-1);
    const float yaw = hero.rotation[2];
    float start[3] = {hero.position[0], hero.position[1], hero.position[2] + 1.0f};
    float frame[16];
    const bool from_model = g_orw->model_frame(t.weapon, frame) == ORW_OK;
    if (from_model) {
        start[0] = frame[12];
        start[1] = frame[13];
        start[2] = frame[14];
    }
    float dir[3] = {std::cos(yaw), std::sin(yaw), 0.0f};
    const bool aimed = auto_aim(start, yaw, hero_slot, dir);
    if (g_shots.size() >= kMaxShots) {
        give_prop(g_shots.front().prop);
        g_shots.erase(g_shots.begin());
    }
    // The registry's levels count from 1.
    const float level_scale = t.level <= 1 ? 1.0f : t.level == 2 ? 1.5f : 2.0f;
    Shot s{};
    for (int i = 0; i < 3; ++i) {
        s.pos[i] = start[i] + dir[i] * 0.4f;
        s.vel[i] = dir[i] * g_tuning.speed;
    }
    s.left = g_tuning.range / g_tuning.speed;
    s.damage = g_tuning.damage * level_scale;
    s.prop = take_prop();
    g_shots.push_back(s);
    flash(s.pos, dir, 0.35f, 4);  // the muzzle flash
    if (!g_logged_first_shot) {
        g_logged_first_shot = true;
        char line[240];
        std::snprintf(line, sizeof line,
                      "first shot: from %s (%.2f %.2f %.2f), yaw %.2f, %s, damage %.2f, speed %.0f, life %.2f s",
                      from_model ? "the model" : "the hero", start[0], start[1], start[2], yaw,
                      aimed ? "auto-aimed" : "straight ahead", s.damage, g_tuning.speed, s.left);
        log(line);
    }
}

void on_trigger(void*, const orw_trigger* t) {
    if (!t || !t->held || !t->ready) return;
    if (g_orw->shoot(t->weapon) != ORW_OK) return;
    fire(*t);
}

// Each tick: move each shot, and end it on what it meets.
void move_shots(float dt) {
    if (g_mesh_ok && g_mod->play_status().loads != g_props_loads && (!g_shots.empty() || !g_flashes.empty())) {
        // A new level load took the props: drop what flew in the old one.
        g_shots.clear();
        g_flashes.clear();
        forget_props();
        g_props_loads = g_mod->play_status().loads;
    }
    update_flashes();
    if (g_shots.empty()) return;
    const int hero_slot = g_mod->figure_slot(-1);
    const std::vector<openrac_moby> creatures = live_creatures(hero_slot);
    std::vector<Shot> kept;
    kept.reserve(g_shots.size());
    for (Shot& s : g_shots) {
        float next[3];
        for (int i = 0; i < 3; ++i) next[i] = s.pos[i] + s.vel[i] * dt;
        const Contact c = trace(s.pos, next, creatures, hero_slot);
        if (c.t <= 1.0f) {
            if (c.moby >= 0) {
                const float v[3] = {s.vel[0] * dt, s.vel[1] * dt, s.vel[2] * dt};
                const int32_t r = g_orw->post_hit(g_weapon, c.moby, s.damage, c.point, v);
                if (r == ORW_OK && !g_logged_first_hit) {
                    g_logged_first_hit = true;
                    log("first hit: slot " + std::to_string(c.moby) + ", damage " + std::to_string(s.damage));
                } else if (r != ORW_OK && !g_logged_hit_refused) {
                    g_logged_hit_refused = true;
                    log("a hit was refused (" + std::to_string(r) + "): the Blaster is no longer in hand?");
                }
            }
            give_prop(s.prop);
            flash(c.point, s.vel, 0.6f, 8);  // the impact
            continue;
        }
        for (int i = 0; i < 3; ++i) s.pos[i] = next[i];
        s.left -= dt;
        if (s.left <= 0.0f) {
            give_prop(s.prop);
            continue;
        }
        pose(s.prop, s.pos, s.vel, 0.9f, 0.14f, 1.0f);
        kept.push_back(s);
    }
    g_shots.swap(kept);
}

// ---- registration ----

void register_blaster() {
    g_orw = g_mod->service<orw_service_v1>(ORW_SERVICE_NAME, ORW_SERVICE_VERSION);
    if (!g_orw || g_orw->size < sizeof(orw_service_v1)) {
        g_orw = nullptr;
        log("openrac-weapons' service " + std::string(ORW_SERVICE_NAME) + " v1 not found: the Blaster is off");
        return;
    }
    orw_weapon_desc d{};
    d.size = sizeof d;
    d.owner = kModId;
    d.id = "rac1-blaster/blaster";
    d.name = "Blaster (RaC1)";
    d.description = "The first Ratchet & Clank's Blaster: rapid bolts with a little auto-aim.";
    d.look = 30;  // the Lancer's hand pose (its fire is never used)
    d.max_ammo = 200;
    d.starting_ammo = 200;
    d.cooldown_seconds = 0.1f;  // RaC1: a shot every 6 frames at 60
    d.flags = ORW_FLAG_DRY_FIRE | ORW_FIRE_CUSTOM;
    d.level_count = 3;
    d.level_xp[0] = 3000;
    d.level_xp[1] = 9000;
    d.level_max_ammo[0] = 200;
    d.level_max_ammo[1] = 250;
    d.level_max_ammo[2] = 300;
    d.ammo_price = 5;
    d.model_game = "rac1";
    d.model_source = "level_00/mobys/moby_168.glb";
    d.model_scale = g_mod->setting<float>("model_scale");
    const int32_t r = g_orw->register_weapon(&d, on_trigger, nullptr, &g_weapon);
    log("registered with openrac-weapons: " + std::string(r == ORW_OK ? "ok" : "refused (" + std::to_string(r) + ")"));
    if (r != ORW_OK) {
        g_weapon = 0;
        return;
    }
    apply_model_placement();
}

// ---- menu ----

enum : std::uint32_t { kMenuEquip = 1, kMenuInfo };

void on_tick_boundary() {
    if (!g_menu) return;
    std::uint32_t action;
    while ((action = g_mod->take_developer_menu_action()) != 0) {
        if (action == kMenuEquip && g_orw && g_weapon) {
            const int32_t r = g_orw->grant_and_equip(g_weapon);
            log("put in hand: " + std::string(r == ORW_OK ? "asked" : "refused (" + std::to_string(r) + ")"));
        }
    }
    std::string info = "off (see the log)";
    if (g_orw && g_weapon) {
        orw_weapon_info w{};
        w.size = sizeof w;
        if (g_orw->info(g_weapon, &w) == ORW_OK) {
            info = !w.owned ? "not owned"
                            : "ammo " + std::to_string(w.ammo) + "/" + std::to_string(w.max_ammo) + ", level " +
                                  std::to_string(w.level) + ", XP " + std::to_string(w.xp) +
                                  (w.in_hand ? ", in hand" : "");
        }
    }
    g_mod->menu_look(kMenuInfo, OPENRAC_DEVELOPER_MENU_INFO, info.c_str());
}

void make_menu(openrac::Mod& mod) {
    static const openrac_developer_menu_item items[] = {
        {"Put the Blaster in hand", nullptr, kMenuEquip, "RaC1 Blaster"},
        {"Blaster", nullptr, kMenuInfo, "RaC1 Blaster"},
    };
    g_menu = mod.developer_menu("RaC1 Blaster", items, sizeof items / sizeof items[0]);
    if (!g_menu) {
        log("this OpenRAC has no mod tabs in its menu: put the Blaster in hand from Custom weapons");
        return;
    }
    mod.menu_look(kMenuInfo, OPENRAC_DEVELOPER_MENU_INFO);
    mod.on_tick_boundary([](std::uint32_t) { on_tick_boundary(); });
}

float g_tick_seconds = 1.0f / 60.0f;

void load(openrac::Mod& mod) {
    g_mod = &mod;
    if (!mod.has_services()) {
        log("this OpenRAC carries no services between mods: the Blaster needs openrac-weapons' service");
        return;
    }
    // PAL ticks at 50 a second.
    const std::string disc(mod.version());
    g_tick_seconds = disc == "pal" ? 1.0f / 50.0f : 1.0f / 60.0f;
    read_settings();
    g_mesh_ok = write_bolt_mesh(mod);
    mod.on_mods_loaded([] { register_blaster(); });
    if (mod.has_settings_set()) {
        mod.on_settings([] {
            read_settings();
            apply_model_placement();
        });
    }
    mod.on_frame([] { move_shots(g_tick_seconds); });
    make_menu(mod);
    log("loaded (" + disc + "); registers with openrac-weapons when every mod has loaded");
}

}  // namespace

OPENRAC_MOD_CPP("rac1-blaster", "0.2.0", load)
