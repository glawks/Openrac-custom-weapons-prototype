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
// as the weapon in hand's, so the kill gives the Blaster XP. The shots are drawn with the game's
// own particles.
#include "openrac/mod.hpp"
#include "openrac-weapons/service.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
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

// ---- shots ----

struct Shot {
    float pos[3];
    float vel[3];     // units a second
    float left;       // seconds to live
    float damage;
};
std::vector<Shot> g_shots;
constexpr std::size_t kMaxShots = 48;

// Logged once each, so a refusal does not flood the log.
bool g_logged_first_shot = false, g_logged_first_hit = false, g_logged_particles = false,
     g_logged_collision = false, g_logged_hit_refused = false;

float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float len3(const float a[3]) { return std::sqrt(dot3(a, a)); }

// Packed particle colours: alpha in the top byte (0x80 the game's full).
constexpr std::uint32_t kBoltColor = 0x8030E0FFu;
constexpr std::uint32_t kBoltFade = 0x000060FFu;

void particle(std::uint32_t kind, const float at[3], const float vel[3], float size, std::uint32_t life,
              std::uint32_t color, std::uint32_t color_end, std::uint32_t flags = 0) {
    openrac_particle_spawn p{};
    p.size = sizeof p;
    p.kind = kind;
    for (int i = 0; i < 3; ++i) {
        p.position[i] = at[i];
        p.velocity[i] = vel ? vel[i] : 0.0f;
    }
    p.particle_size = size;
    p.life_ticks = life;
    p.color = color;
    p.color_end = color_end;
    p.flags = flags;
    p.texture = -1;
    p.blend = -1;
    const int r = g_mod->particle_spawn_ex(p);
    if (r != OPENRAC_HOOK_OK && r != OPENRAC_HOOK_FULL && !g_logged_particles) {
        g_logged_particles = true;
        log("particles refused (" + std::to_string(r) + "): shots still fly and hit, unseen");
    }
}

// The nearest live creature in the aim cone and in sight, aimed at its middle. False for none.
bool auto_aim(const float from[3], float yaw, int hero_slot, float out_dir[3]) {
    if (g_tuning.aim_range <= 0.0f) return false;
    const float cone = std::cos(g_tuning.aim_cone * kPi / 180.0f);
    const float fwd[3] = {std::cos(yaw), std::sin(yaw), 0.0f};
    float best = 0.0f;
    bool found = false;
    for (const openrac_moby& m : g_mod->moby_list()) {
        if (!(m.flags & OPENRAC_MOBY_CREATURE) || (m.flags & OPENRAC_MOBY_DEAD) || m.state >= 0x80) continue;
        if (m.slot == hero_slot) continue;
        const float to[3] = {m.position[0], m.position[1], m.position[2] + 0.5f};
        float d[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
        const float dist = len3(d);
        if (dist < 0.5f || dist > g_tuning.aim_range) continue;
        const float flat[3] = {d[0], d[1], 0.0f};
        const float flat_len = len3(flat);
        if (flat_len < 0.01f || dot3(flat, fwd) / flat_len < cone) continue;
        // Something of the level in between: not in sight.
        openrac_line_hit hit{};
        if (g_mod->collision_line(from, to, hit, OPENRAC_LINE_LEVEL, hero_slot) && hit.hit) continue;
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
    if (g_shots.size() >= kMaxShots) g_shots.erase(g_shots.begin());
    const float level_scale = t.level == 0 ? 1.0f : t.level == 1 ? 1.5f : 2.0f;
    Shot s{};
    for (int i = 0; i < 3; ++i) {
        s.pos[i] = start[i] + dir[i] * 0.4f;
        s.vel[i] = dir[i] * g_tuning.speed;
    }
    s.left = g_tuning.range / g_tuning.speed;
    s.damage = g_tuning.damage * level_scale;
    g_shots.push_back(s);
    particle(OPENRAC_PARTICLE_BURST, s.pos, nullptr, 0.35f, 6, kBoltColor, kBoltFade);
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
    if (g_shots.empty()) return;
    const int hero_slot = g_mod->figure_slot(-1);
    std::vector<Shot> kept;
    kept.reserve(g_shots.size());
    for (Shot& s : g_shots) {
        float next[3];
        for (int i = 0; i < 3; ++i) next[i] = s.pos[i] + s.vel[i] * dt;
        openrac_line_hit hit{};
        const bool asked = g_mod->collision_line(s.pos, next, hit, OPENRAC_LINE_LEVEL | OPENRAC_LINE_MOBYS, hero_slot);
        if (!asked && !g_logged_collision) {
            g_logged_collision = true;
            log("collision_line refused: shots fly through everything");
        }
        if (asked && hit.hit) {
            if (hit.moby >= 0) {
                const float v[3] = {s.vel[0] * dt, s.vel[1] * dt, s.vel[2] * dt};
                const int32_t r = g_orw->post_hit(g_weapon, hit.moby, s.damage, hit.point, v);
                if (r == ORW_OK && !g_logged_first_hit) {
                    g_logged_first_hit = true;
                    log("first hit: slot " + std::to_string(hit.moby) + ", damage " + std::to_string(s.damage));
                } else if (r != ORW_OK && !g_logged_hit_refused) {
                    g_logged_hit_refused = true;
                    log("a hit was refused (" + std::to_string(r) + "): the Blaster is no longer in hand?");
                }
            }
            const float up[3] = {hit.normal[0] * 0.05f, hit.normal[1] * 0.05f, hit.normal[2] * 0.05f};
            particle(OPENRAC_PARTICLE_BURST, hit.point, nullptr, 0.5f, 10, kBoltColor, kBoltFade);
            particle(OPENRAC_PARTICLE_SPARK, hit.point, up, 0.15f, 12, kBoltColor, kBoltFade, OPENRAC_PARTICLE_CHILDREN);
            continue;
        }
        // The bolt: one particle where it is, one half a step back (a short streak).
        const float mid[3] = {(s.pos[0] + next[0]) * 0.5f, (s.pos[1] + next[1]) * 0.5f, (s.pos[2] + next[2]) * 0.5f};
        particle(OPENRAC_PARTICLE_SPARK, next, nullptr, 0.22f, 3, kBoltColor, kBoltFade);
        particle(OPENRAC_PARTICLE_SPARK, mid, nullptr, 0.16f, 3, kBoltColor, kBoltFade);
        for (int i = 0; i < 3; ++i) s.pos[i] = next[i];
        s.left -= dt;
        if (s.left > 0.0f) kept.push_back(s);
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
                                  std::to_string(w.level + 1) + ", XP " + std::to_string(w.xp) +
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

OPENRAC_MOD_CPP("rac1-blaster", "0.1.0", load)
