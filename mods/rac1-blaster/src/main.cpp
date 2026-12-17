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

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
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

// The bolt is a soft glowing sprite: a square in x-y (-0.5..0.5) whose picture is a white disc
// fading to clear at its rim (bolt.png), tinted and drawn additive, turned to face the camera and
// stretched along the bolt's path. Both files are made here, so the mod ships no asset.

std::uint32_t crc32(const unsigned char* p, std::size_t n, std::uint32_t c = 0) {
    c = ~c;
    for (std::size_t i = 0; i < n; ++i) {
        c ^= p[i];
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

std::vector<char> make_glow_png() {
    constexpr int kSide = 64;
    std::vector<unsigned char> raw;
    for (int y = 0; y < kSide; ++y) {
        raw.push_back(0);  // filter: none
        for (int x = 0; x < kSide; ++x) {
            const float r = std::hypot(x - 31.5f, y - 31.5f) / 32.0f;
            const float a = std::fmax(0.0f, 1.0f - r);
            raw.insert(raw.end(), {255, 255, 255, static_cast<unsigned char>(std::lround(255.0f * a * a))});
        }
    }
    // zlib with one stored block (no compression), then its Adler-32.
    std::vector<unsigned char> z = {0x78, 0x01, 0x01};
    const std::uint16_t len = static_cast<std::uint16_t>(raw.size());
    z.insert(z.end(), {static_cast<unsigned char>(len & 0xFF), static_cast<unsigned char>(len >> 8),
                       static_cast<unsigned char>(~len & 0xFF), static_cast<unsigned char>((~len >> 8) & 0xFF)});
    z.insert(z.end(), raw.begin(), raw.end());
    std::uint32_t a = 1, b = 0;
    for (unsigned char c : raw) {
        a = (a + c) % 65521;
        b = (b + a) % 65521;
    }
    const std::uint32_t adler = (b << 16) | a;
    for (int i = 3; i >= 0; --i) z.push_back(static_cast<unsigned char>(adler >> (8 * i)));
    std::vector<char> png = {'\x89', 'P', 'N', 'G', '\r', '\n', '\x1a', '\n'};
    auto chunk = [&png](const char tag[4], const std::vector<unsigned char>& data) {
        const std::uint32_t n = static_cast<std::uint32_t>(data.size());
        for (int i = 3; i >= 0; --i) png.push_back(static_cast<char>(n >> (8 * i)));
        std::vector<unsigned char> td(tag, tag + 4);
        td.insert(td.end(), data.begin(), data.end());
        png.insert(png.end(), td.begin(), td.end());
        const std::uint32_t c = crc32(td.data(), td.size());
        for (int i = 3; i >= 0; --i) png.push_back(static_cast<char>(c >> (8 * i)));
    };
    std::vector<unsigned char> ihdr = {0, 0, 0, kSide, 0, 0, 0, kSide, 8, 6, 0, 0, 0};
    chunk("IHDR", ihdr);
    chunk("IDAT", z);
    chunk("IEND", {});
    return png;
}

std::vector<char> make_bolt_glb() {
    const float pos[4][3] = {{-0.5f, -0.5f, 0}, {0.5f, -0.5f, 0}, {0.5f, 0.5f, 0}, {-0.5f, 0.5f, 0}};
    const float nrm[4][3] = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
    const float uv[4][2] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    const std::uint16_t idx[6] = {0, 1, 2, 0, 2, 3};
    std::vector<char> bin(sizeof pos + sizeof nrm + sizeof uv + sizeof idx);
    std::size_t at = 0;
    for (auto [p, n] : {std::pair<const void*, std::size_t>{pos, sizeof pos}, {nrm, sizeof nrm}, {uv, sizeof uv}, {idx, sizeof idx}}) {
        std::memcpy(bin.data() + at, p, n);
        at += n;
    }
    while (bin.size() % 4) bin.push_back(0);
    char json[1800];
    std::snprintf(json, sizeof json,
                  "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0}],"
                  "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,\"TEXCOORD_0\":2},"
                  "\"indices\":3,\"material\":0}]}],"
                  "\"images\":[{\"uri\":\"bolt.png\"}],\"textures\":[{\"source\":0}],"
                  "\"materials\":[{\"doubleSided\":true,\"alphaMode\":\"BLEND\",\"pbrMetallicRoughness\":"
                  "{\"baseColorTexture\":{\"index\":0},\"metallicFactor\":0.0}}],"
                  "\"buffers\":[{\"byteLength\":%u}],"
                  "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":48},{\"buffer\":0,\"byteOffset\":48,"
                  "\"byteLength\":48},{\"buffer\":0,\"byteOffset\":96,\"byteLength\":32},{\"buffer\":0,\"byteOffset\":128,"
                  "\"byteLength\":12}],"
                  "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":4,\"type\":\"VEC3\","
                  "\"min\":[-0.5,-0.5,0],\"max\":[0.5,0.5,0]},"
                  "{\"bufferView\":1,\"componentType\":5126,\"count\":4,\"type\":\"VEC3\"},"
                  "{\"bufferView\":2,\"componentType\":5126,\"count\":4,\"type\":\"VEC2\"},"
                  "{\"bufferView\":3,\"componentType\":5123,\"count\":6,\"type\":\"SCALAR\"}]}",
                  static_cast<unsigned>(bin.size()));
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
    const std::vector<char> png = make_glow_png();
    std::ofstream(own / "bolt.png", std::ios::binary | std::ios::trunc)
        .write(png.data(), static_cast<std::streamsize>(png.size()));
    const std::vector<char> glb = make_bolt_glb();
    std::ofstream out(own / kBoltMesh, std::ios::binary | std::ios::trunc);
    out.write(glb.data(), static_cast<std::streamsize>(glb.size()));
    if (!out) log("cannot write " + (own / kBoltMesh).u8string() + ": bolts are not drawn");
    return static_cast<bool>(out);
}
bool g_mesh_ok = false;

// ---- the muzzle ----

// The muzzle in the model's own coordinates: the middle of the barrel's front rim. RaC1's
// Blaster points down its -y axis, so the rim is the vertices nearest its lowest y. Read from the
// copy openrac-weapons made of the model; the settings' muzzle offsets are added.
float g_muzzle[3] = {0.0f, -4.4f, 0.0f};

// The integer after `"key":` inside json[from, to), or `fallback`.
long json_int(const std::string& json, std::size_t from, std::size_t to, const char* key, long fallback) {
    const std::string k = std::string("\"") + key + "\":";
    const std::size_t at = json.find(k, from);
    if (at == std::string::npos || at >= to) return fallback;
    return std::strtol(json.c_str() + at + k.size(), nullptr, 10);
}

// The bounds [begin, end) of the n-th {...} object of the array named `name`.
bool json_nth(const std::string& json, const char* name, long n, std::size_t* begin, std::size_t* end) {
    std::size_t at = json.find(std::string("\"") + name + "\"");
    if (at == std::string::npos) return false;
    at = json.find('[', at);
    if (at == std::string::npos) return false;
    long index = -1;
    int depth = 0;
    for (std::size_t i = at + 1; i < json.size(); ++i) {
        const char c = json[i];
        if (c == '{') {
            if (depth++ == 0 && ++index == n) *begin = i;
        } else if (c == '}') {
            if (--depth == 0 && index == n) {
                *end = i + 1;
                return true;
            }
        } else if (c == ']' && depth == 0) {
            return false;
        }
    }
    return false;
}

bool find_muzzle(openrac::Mod& mod, float out[3]) {
    const fs::path glb_path = fs::u8path(mod.plugins_folder()) / "openrac-weapons" / "models" / "rac1" / "level_00" /
                              "mobys" / "moby_168.glb";
    std::ifstream in(glb_path, std::ios::binary);
    const std::vector<char> glb((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (glb.size() < 28 || std::memcmp(glb.data(), "glTF", 4) != 0) return false;
    std::uint32_t jlen = 0, blen = 0;
    std::memcpy(&jlen, glb.data() + 12, 4);
    if (20 + static_cast<std::size_t>(jlen) + 8 > glb.size()) return false;
    const std::string json(glb.data() + 20, jlen);
    std::memcpy(&blen, glb.data() + 20 + jlen, 4);
    const std::size_t bin = 28 + jlen;
    const long position = json_int(json, 0, json.size(), "POSITION", -1);
    std::size_t ab = 0, ae = 0, vb = 0, ve = 0;
    if (position < 0 || !json_nth(json, "accessors", position, &ab, &ae)) return false;
    if (json_int(json, ab, ae, "componentType", 0) != 5126) return false;
    const long view = json_int(json, ab, ae, "bufferView", -1);
    const long count = json_int(json, ab, ae, "count", 0);
    const long acc_offset = json_int(json, ab, ae, "byteOffset", 0);
    if (view < 0 || count <= 0 || !json_nth(json, "bufferViews", view, &vb, &ve)) return false;
    const long view_offset = json_int(json, vb, ve, "byteOffset", 0);
    const long stride = json_int(json, vb, ve, "byteStride", 12);
    const std::size_t first = bin + static_cast<std::size_t>(view_offset + acc_offset);
    if (stride < 12 || first + static_cast<std::size_t>(stride) * static_cast<std::size_t>(count - 1) + 12 > bin + blen ||
        bin + blen > glb.size()) {
        return false;
    }
    std::vector<std::array<float, 3>> v(static_cast<std::size_t>(count));
    float min_y = 1e9f;
    for (long i = 0; i < count; ++i) {
        std::memcpy(v[static_cast<std::size_t>(i)].data(), glb.data() + first + static_cast<std::size_t>(stride * i), 12);
        min_y = std::fmin(min_y, v[static_cast<std::size_t>(i)][1]);
    }
    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    int rim = 0;
    for (const auto& p : v) {
        if (p[1] > min_y + 0.25f) continue;
        ++rim;
        for (int i = 0; i < 3; ++i) lo[i] = std::fmin(lo[i], p[i]), hi[i] = std::fmax(hi[i], p[i]);
    }
    if (rim < 3) return false;
    for (int i = 0; i < 3; ++i) out[i] = (lo[i] + hi[i]) * 0.5f;
    char line[200];
    std::snprintf(line, sizeof line, "muzzle from the model: %.2f %.2f %.2f (%d rim vertices of %ld)", out[0], out[1],
                  out[2], rim, count);
    log(line);
    return true;
}

// ---- the model's animation (RaC1's clips: 0 opening, 1 idle, 4 firing; 60 keys a second) ----

long g_tick = 0;
long g_last_trigger = -100;  // the last tick the Blaster was in hand
long g_since = 0;            // the tick it came into hand
long g_last_shot = -1;
long g_burst = 0;
bool g_logged_animate = false;

void animate(uint32_t weapon) {
    if (!g_orw || g_orw->size < offsetof(orw_service_v1, model_animate) + sizeof(void*) || !g_orw->model_animate) return;
    int clip = 1;
    long key = 0;
    if (g_last_shot >= 0 && g_tick - g_last_shot < 8) {
        clip = 4;
        key = (g_tick - g_burst) % 30;
    } else if (g_tick - g_since < 54) {
        clip = 0;
        key = g_tick - g_since + 1;
    }
    const int32_t r = g_orw->model_animate(weapon, clip, static_cast<float>(key) / 60.0f, 0);
    if (r != ORW_OK && !g_logged_animate && g_tick - g_since > 30) {
        g_logged_animate = true;
        log("the model's animation was refused (" + std::to_string(r) + "): it stays in its bind pose");
    }
}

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

// The camera, read once a tick (sprites turn to face it).
float g_camera[3] = {0, 0, 0};
bool g_have_camera = false;

// Poses a sprite prop at `pos`, stretched `length` along `dir` and `width` across, turned about
// `dir` to face the camera, tinted `rgba`, drawn additive.
void pose(int id, const float pos[3], const float dir[3], float length, float width, const float rgba[4]) {
    if (id < 0) return;
    float d[3] = {dir[0], dir[1], dir[2]};
    float l = len3(d);
    if (l < 1e-5f) {
        d[0] = 1, d[1] = 0, d[2] = 0;
        l = 1;
    }
    for (float& x : d) x /= l;
    float view[3] = {g_camera[0] - pos[0], g_camera[1] - pos[1], g_camera[2] - pos[2]};
    if (!g_have_camera || len3(view) < 1e-4f) view[0] = 0, view[1] = 0, view[2] = 1;
    float across[3];
    cross3(d, view, across);
    float al = len3(across);
    if (al < 1e-4f) {  // looking straight along the path: any side will do
        const float up[3] = {0, 0, 1};
        cross3(d, up, across);
        al = len3(across);
        if (al < 1e-4f) across[0] = 0, across[1] = 1, across[2] = 0, al = 1;
    }
    for (float& x : across) x /= al;
    float n[3];
    cross3(d, across, n);
    const float m[16] = {d[0] * length,      d[1] * length,      d[2] * length,      0,
                         across[0] * width,  across[1] * width,  across[2] * width,  0,
                         n[0],               n[1],               n[2],               0,
                         pos[0],             pos[1],             pos[2],             1};
    g_mod->prop_pose(id, m, rgba, OPENRAC_PROP_ADD);
    g_mod->prop_hide(id, false);
}

// RaC1's Blaster bolt: a hot yellow-white core in an orange glow.
constexpr float kBoltTint[4] = {1.0f, 0.75f, 0.25f, 1.0f};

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
        const float tint[4] = {kBoltTint[0], kBoltTint[1], kBoltTint[2], k};
        const float size = f.size * (1.5f - 0.5f * k);
        pose(f.prop, f.pos, f.dir, size, size, tint);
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
        const float mx = g_muzzle[0] + g_mod->setting<float>("muzzle_x");
        const float my = g_muzzle[1] + g_mod->setting<float>("muzzle_y");
        const float mz = g_muzzle[2] + g_mod->setting<float>("muzzle_z");
        for (int i = 0; i < 3; ++i) start[i] = frame[i] * mx + frame[4 + i] * my + frame[8 + i] * mz + frame[12 + i];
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
        s.pos[i] = start[i];
        s.vel[i] = dir[i] * g_tuning.speed;
    }
    s.left = g_tuning.range / g_tuning.speed;
    s.damage = g_tuning.damage * level_scale;
    s.prop = take_prop();
    g_shots.push_back(s);
    flash(s.pos, dir, 0.45f, 4);  // the muzzle flash
    // The firing clip: one clock per burst (a pause of over 6 ticks starts a new one).
    if (g_last_shot < 0 || g_tick - g_last_shot > 6) g_burst = g_tick;
    g_last_shot = g_tick;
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
    if (!t) return;
    if (g_tick - g_last_trigger > 1) {  // just came into hand: the opening clip
        g_since = g_tick;
        g_last_shot = -1;
    }
    g_last_trigger = g_tick;
    if (t->held && t->ready && g_orw->shoot(t->weapon) == ORW_OK) fire(*t);
    animate(t->weapon);
}

// Each tick: move each shot, and end it on what it meets.
void move_shots(float dt) {
    ++g_tick;
    if (g_mesh_ok && g_mod->play_status().loads != g_props_loads && (!g_shots.empty() || !g_flashes.empty())) {
        // A new level load took the props: drop what flew in the old one.
        g_shots.clear();
        g_flashes.clear();
        forget_props();
        g_props_loads = g_mod->play_status().loads;
    }
    g_have_camera = g_mod->camera_position(g_camera);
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
        pose(s.prop, s.pos, s.vel, 1.1f, 0.35f, kBoltTint);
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
    if (!find_muzzle(*g_mod, g_muzzle)) log("muzzle not found in the model: using 0 -4.4 0 (tune muzzle_x/y/z)");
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

OPENRAC_MOD_CPP("rac1-blaster", "0.3.0", load)
