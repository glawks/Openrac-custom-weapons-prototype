// openrac-weapons, Phase 4b prototype (docs/07-phase4-plan.md, docs/10-phase4b-plan.md).
//
// The core registry (src/core) plus the RaC2 proxy backend (src/backend/rac2): two test weapons,
// each with its own ammo, cooldown, experience and levels, shown through the one borrowed item id
// 33. Kills made with a custom weapon raise its own experience (Moby_RecordDeath, shot tracking),
// kept in the mod's save sidecar. A tab of its own in OpenRAC's menu ("Custom weapons") puts either
// in hand and buys ammo; a small overlay HUD shows the one in hand.
//
// Runs on all three discs (NTSC-U v1.01, PAL, NTSC-U v2.00): each one's borrowed id passed the
// runtime check (docs/04-probe-results.md). A disc not in kVerifiedDiscs loads with weapons off.
#include "openrac/games/rac2.hpp"
#include "openrac/mod.hpp"

#include "backend/rac2/discs.hpp"
#include "backend/rac2/proxy_backend.hpp"
#include "backend/rac2/sdk_engine.hpp"
#include "core/registry.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace r2 = orw::rac2;

constexpr const char* kModId = "openrac-weapons";
constexpr const char* kLogPrefix = "[orw] ";
// Discs whose borrowed id passed the runtime check.
constexpr const char* kVerifiedDiscs[] = {"ntsc", "pal", "ntsc2"};

// Pad report bits (docs/scripts.md, "The pad report"): a bit is clear while its button is held.
constexpr std::uint16_t kPadCircle = 0x2000;  // fire in Going Commando's default controls
constexpr int kCirclePressure = 11;

openrac::Mod* g_mod = nullptr;
const r2::Disc* g_disc = nullptr;
orw::Registry g_registry;
std::unique_ptr<r2::SdkEngine> g_engine;
std::unique_ptr<r2::ProxyBackend> g_backend;

orw::Handle g_weapon_a = orw::kNoWeapon;
orw::Handle g_weapon_b = orw::kNoWeapon;
orw::Handle g_weapon_c = orw::kNoWeapon;

bool g_debug_grant = true;
bool g_hud = true;
bool g_verified = false;

// What the overlay draws, made on the game's thread each tick (the overlay may run on the
// window's thread, so it reads only this copy).
struct HudSnapshot {
    bool show = false;
    std::string name;
    std::string ammo;
    std::string level;
    float progress = 0.0f;   // 0..1 to the next level; < 0 at the last level
    int level_up_ticks = 0;  // "LEVEL UP" shown while above 0
};
std::mutex g_hud_mutex;
HudSnapshot g_hud_snapshot;
int g_level_up_ticks = 0;

// The mod's tab in OpenRAC's menu. Presses reach the mod at the tick boundary after the menu
// closes (the menu pauses the game); the tick then carries them out.
enum MenuAction : std::uint32_t {
    kMenuA = 1,
    kMenuB,
    kMenuRelease,
    kMenuRefill,
    kMenuBuyA,
    kMenuBuyB,
    kMenuXpA,
    kMenuXpB,
    kMenuInfoHand,
    kMenuInfoA,
    kMenuInfoB,
    kMenuInfoLevelA,
    kMenuInfoLevelB,
    kMenuC,
    kMenuInfoC,
    kMenuInfoModel,
    kMenuXpC,
    kMenuInfoLevelC,
    kMenuProbeHit,
    kMenuProbeKill,
};
bool g_menu = false;
bool g_menu_request = false;
orw::Handle g_menu_want = orw::kNoWeapon;
bool g_menu_refill = false;
float g_probe_damage = 0.0f;  // phase 4c-1: a hit to post this tick (0 none)
int g_hits_logged = 0;
orw::Handle g_menu_buy = orw::kNoWeapon;
orw::Handle g_menu_xp = orw::kNoWeapon;
std::uint64_t g_menu_shown_revision = ~0ull;
std::uint64_t g_saved_revision = ~0ull;

void log(const std::string& line) { g_mod->info(kLogPrefix + line); }

bool disc_verified(const char* version) {
    for (const char* v : kVerifiedDiscs) {
        if (std::strcmp(v, version) == 0) return true;
    }
    return false;
}

// ---- the RaC1 Blaster's model (phase 4b) ----
//
// It is RaC1 game data, so it is never shipped: OpenRAC's prepared RaC1 data has it as a .glb
// (port/<version>/level_00/mobys/moby_168.glb, its textures beside it under textures/). The mod
// copies it, with the pictures its .glb names, into its own folder, where prop_create reads.
namespace fs = std::filesystem;
constexpr const char* kBlasterModel = "rac1/mobys/moby_168.glb";
std::string g_model_status = "not tried";

std::vector<char> read_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<char>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

bool write_file(const fs::path& p, const std::vector<char>& data) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}

// The "uri" values in a .glb's JSON chunk (its external pictures).
std::vector<std::string> glb_uris(const std::vector<char>& glb) {
    std::vector<std::string> uris;
    if (glb.size() < 20 || std::memcmp(glb.data(), "glTF", 4) != 0) return uris;
    std::uint32_t len = 0;
    std::memcpy(&len, glb.data() + 12, 4);
    if (len > glb.size() - 20 || std::memcmp(glb.data() + 16, "JSON", 4) != 0) return uris;
    const std::string json(glb.data() + 20, len);
    std::size_t at = 0;
    while ((at = json.find("\"uri\"", at)) != std::string::npos) {
        const std::size_t open = json.find('"', json.find(':', at) + 1);
        const std::size_t close = open == std::string::npos ? open : json.find('"', open + 1);
        if (close == std::string::npos) break;
        const std::string uri = json.substr(open + 1, close - open - 1);
        if (uri.rfind("data:", 0) != 0) uris.push_back(uri);
        at = close + 1;
    }
    return uris;
}

// Copies the model into the mod's folder. Returns its path there, or "" (g_model_status says why).
std::string prepare_blaster_model(openrac::Mod& mod) {
    std::string rac1;
    const int got = mod.game_data_dir("rac1", rac1);
    if (got <= 0) {
        g_model_status = got == 0 ? "RaC1 is not installed or prepared" : "this OpenRAC cannot read RaC1's data";
        return "";
    }
    const std::string plugins = mod.plugins_folder();
    const fs::path own = fs::u8path(plugins) / kModId;
    if (plugins.empty() || !fs::exists(own / "openrac-mod.json")) {
        g_model_status = "cannot find this mod's folder (" + plugins + ")";
        return "";
    }
    std::error_code ec;
    fs::path source;
    for (const auto& dir : fs::directory_iterator(fs::u8path(rac1) / "port", ec)) {
        const fs::path glb = dir.path() / "level_00" / "mobys" / "moby_168.glb";
        if (fs::exists(glb, ec)) {
            source = glb;
            break;
        }
    }
    if (source.empty()) {
        g_model_status = "no port/<version>/level_00/mobys/moby_168.glb in " + rac1;
        return "";
    }
    const std::vector<char> glb = read_file(source);
    const fs::path target = own / fs::u8path(kBlasterModel);
    if (glb.empty() || !write_file(target, glb)) {
        g_model_status = "cannot copy " + source.u8string() + " to " + target.u8string();
        return "";
    }
    int pictures = 0;
    for (const std::string& uri : glb_uris(glb)) {
        const fs::path rel = fs::u8path(uri).lexically_normal();
        const fs::path from = (source.parent_path() / rel).lexically_normal();
        const fs::path to = (target.parent_path() / rel).lexically_normal();
        // Only pictures that stay inside the copied tree (level_00/ there, rac1/ here).
        const std::string inside = (own / "rac1").lexically_normal().u8string();
        if (rel.is_absolute() || to.u8string().rfind(inside, 0) != 0) continue;
        const std::vector<char> data = read_file(from);
        if (data.empty() || !write_file(to, data)) {
            g_model_status = "cannot copy the picture " + uri;
            return "";
        }
        ++pictures;
    }
    g_model_status = "from " + source.u8string() + " (" + std::to_string(glb.size()) + " bytes, " +
                     std::to_string(pictures) + " pictures)";
    return kBlasterModel;
}

void apply_model_placement() {
    if (!g_registry.valid(g_weapon_c)) return;
    const float offset[3] = {g_mod->setting<float>("blaster_x"), g_mod->setting<float>("blaster_y"),
                             g_mod->setting<float>("blaster_z")};
    const float rotation[3] = {g_mod->setting<float>("blaster_rot_x"), g_mod->setting<float>("blaster_rot_y"),
                               g_mod->setting<float>("blaster_rot_z")};
    const orw::Result r = g_registry.set_model_placement(g_weapon_c, g_mod->setting<float>("blaster_scale"), offset, rotation);
    char line[200];
    std::snprintf(line, sizeof line, "Blaster model placement: scale %.4f, offset %.3f %.3f %.3f, rotation %.0f %.0f %.0f: %s",
                  g_mod->setting<float>("blaster_scale"), offset[0], offset[1], offset[2], rotation[0], rotation[1],
                  rotation[2], orw::to_string(r));
    log(line);
}

// Setting "hide_mode": how the held Lancer is hidden under a custom weapon's own model.
void apply_hide_mode() {
    const std::string mode = g_mod->setting<std::string>("hide_mode");
    const int m = mode == "visuals" ? 1 : mode == "hide" ? 2 : mode == "none" ? 3 : 0;
    g_engine->set_hide_mode(m);
    log("held weapon hide mode: " + mode);
}

void register_test_weapons() {
    using r2::ProxyBackend;
    // Experience is in the game's own units (the per-item XP array's, compared by the game as
    // value >> 5), so a kill is worth to a custom weapon what it is worth to the look's weapon.
    orw::WeaponDef a;
    a.id = "openrac-weapons/test-a";
    a.name = "Test Rifle";
    a.description = "Phase 4 test: Lancer look, fast shots, four levels with more ammo each.";
    a.presentation = ProxyBackend::look(30);
    a.max_ammo = 120;
    a.starting_ammo = 120;
    a.cooldown_seconds = 0.15f;
    a.flags = orw::kFlagDryFire;  // holdable when empty, as the game's own weapons are
    a.level_xp = {3000, 9000, 20000};
    a.level_max_ammo = {120, 150, 180, 200};
    a.ammo_price = 10;

    orw::WeaponDef b;
    b.id = "openrac-weapons/test-b";
    b.name = "Test Lobber";
    b.description = "Phase 4 test: Gravity Bomb look, slow bombs; its look changes at level 3.";
    b.presentation = ProxyBackend::look(42);
    b.max_ammo = 12;
    b.starting_ammo = 12;
    b.cooldown_seconds = 1.0f;
    b.flags = orw::kFlagDryFire;
    b.level_xp = {2000, 6000};
    b.level_max_ammo = {12, 16, 20};
    b.level_presentation = {0, 0, ProxyBackend::look(42, ProxyBackend::kMaxVersions)};  // its last row
    b.ammo_price = 100;

    // Phase 4b: the RaC1 Blaster's model on the Lancer's hand pose and fire. Without the model
    // (no RaC1 data) it is a plain Lancer-look weapon.
    orw::WeaponDef c;
    c.id = "openrac-weapons/test-c";
    c.name = "Test Blaster";
    c.description = "Phase 4b test: the RaC1 Blaster's model in hand, Lancer pose and fire.";
    c.presentation = ProxyBackend::look(30);
    c.max_ammo = 200;
    c.starting_ammo = 200;
    c.cooldown_seconds = 0.1f;
    c.flags = orw::kFlagDryFire;
    c.ammo_price = 5;
    c.level_xp = {3000, 9000};          // RaC1 had a Blaster and a Gold Blaster; three levels here
    c.level_max_ammo = {200, 250, 300};
    c.model = prepare_blaster_model(*g_mod);
    c.model_scale = 7.0f / 48.0f;
    log("Blaster model: " + (c.model.empty() ? std::string("none: ") : c.model + " ") + g_model_status);

    for (auto [def, out] : {std::pair{&a, &g_weapon_a}, std::pair{&b, &g_weapon_b}, std::pair{&c, &g_weapon_c}}) {
        if (!ProxyBackend::valid_presentations(*def)) {
            log("register " + def->id + ": a look this backend cannot show");
            continue;
        }
        const orw::Result r = g_registry.register_weapon(kModId, *def, out);
        log("register " + def->id + ": " + orw::to_string(r));
    }
}

// Saves the registry into the mod's save sidecar when anything in it changed.
void store_save_data() {
    if (g_registry.revision() == g_saved_revision) return;
    g_saved_revision = g_registry.revision();
    if (!g_mod->save_data_set(g_registry.save())) log("save_data_set refused");
}

void bind(orw::Handle h) {
    if (h != orw::kNoWeapon && g_debug_grant && !g_registry.state(h)->owned) {
        log("debug grant " + g_registry.def(h)->id + ": " + orw::to_string(g_registry.grant(h)));
    }
    const orw::Result r = g_backend->request_hand(g_registry, h);
    log(std::string("request ") + (h == orw::kNoWeapon ? "none" : g_registry.def(h)->id) + ": " +
        orw::to_string(r));
}

std::string ammo_text(orw::Handle h) {
    const orw::WeaponState* st = g_registry.state(h);
    if (!st) return "not registered";
    if (!st->owned) return "not owned";
    return std::to_string(st->ammo) + "/" + std::to_string(g_registry.max_ammo(h));
}

std::string level_text(orw::Handle h) {
    const orw::WeaponState* st = g_registry.state(h);
    if (!st) return "not registered";
    std::uint32_t into = 0, span = 0;
    g_registry.level_progress(h, &into, &span);
    std::string t = "level " + std::to_string(st->level) + ", XP " + std::to_string(st->xp);
    t += span == 0 ? " (max)" : " (" + std::to_string(into) + "/" + std::to_string(span) + " to next)";
    return t;
}

void make_hud_snapshot() {
    HudSnapshot hud;
    const orw::Handle h = g_backend->in_hand();
    if (g_level_up_ticks > 0) --g_level_up_ticks;
    if (g_hud && h != orw::kNoWeapon) {
        const orw::WeaponState* st = g_registry.state(h);
        hud.show = true;
        hud.name = g_registry.def(h)->name;
        hud.ammo = g_registry.max_ammo(h) > 0 ? std::to_string(st->ammo) + " / " + std::to_string(g_registry.max_ammo(h))
                                              : "endless";
        hud.level = "Lv " + std::to_string(st->level);
        std::uint32_t into = 0, span = 0;
        g_registry.level_progress(h, &into, &span);
        hud.progress = span == 0 ? -1.0f : static_cast<float>(into) / static_cast<float>(span);
        hud.level_up_ticks = g_level_up_ticks;
    }
    std::lock_guard<std::mutex> lock(g_hud_mutex);
    g_hud_snapshot = std::move(hud);
}

// The overlay HUD: a small panel at the bottom left while a custom weapon is in hand.
void draw_hud(const openrac_overlay* o) {
    HudSnapshot hud;
    {
        std::lock_guard<std::mutex> lock(g_hud_mutex);
        hud = g_hud_snapshot;
    }
    if (!hud.show || o == nullptr) return;
    constexpr float x = 16.0f, y = 372.0f, w = 168.0f, h = 52.0f;
    o->rect(o->context, x, y, w, h, 0x101820B0u);
    o->rect(o->context, x, y, 3.0f, h, 0x4FC3F7FFu);
    o->text(o->context, x + 10.0f, y + 5.0f, 13.0f, 0xFFFFFFFFu, hud.name.c_str());
    o->text(o->context, x + 10.0f, y + 21.0f, 11.0f, 0xFFE082FFu, hud.ammo.c_str());
    const float lw = o->text_width(o->context, 11.0f, hud.level.c_str());
    o->text(o->context, x + w - 10.0f - lw, y + 21.0f, 11.0f, 0xFFFFFFFFu, hud.level.c_str());
    // The XP bar to the next level (full and gold at the last level).
    const float bx = x + 10.0f, by = y + 39.0f, bw = w - 20.0f, bh = 5.0f;
    o->rect(o->context, bx, by, bw, bh, 0x00000099u);
    const float p = hud.progress < 0.0f ? 1.0f : std::min(std::max(hud.progress, 0.0f), 1.0f);
    o->rect(o->context, bx, by, bw * p, bh, hud.progress < 0.0f ? 0xFFC107FFu : 0x4FC3F7FFu);
    if (hud.level_up_ticks > 0) {
        const char* up = "LEVEL UP";
        const float uw = o->text_width(o->context, 14.0f, up);
        o->text(o->context, x + (w - uw) / 2.0f, y - 20.0f, 14.0f, 0xFFC107FFu, up);
    }
}

// At the tick boundary: take the menu's presses, and refresh the rows that show state.
void on_tick_boundary() {
    if (!g_menu) return;
    std::uint32_t action;
    while ((action = g_mod->take_developer_menu_action()) != 0) {
        switch (action) {
        case kMenuA: g_menu_want = g_weapon_a, g_menu_request = true; break;
        case kMenuB: g_menu_want = g_weapon_b, g_menu_request = true; break;
        case kMenuC: g_menu_want = g_weapon_c, g_menu_request = true; break;
        case kMenuRelease: g_menu_want = orw::kNoWeapon, g_menu_request = true; break;
        case kMenuRefill: g_menu_refill = true; break;
        case kMenuBuyA: g_menu_buy = g_weapon_a; break;
        case kMenuBuyB: g_menu_buy = g_weapon_b; break;
        case kMenuXpA: g_menu_xp = g_weapon_a; break;
        case kMenuXpB: g_menu_xp = g_weapon_b; break;
        case kMenuXpC: g_menu_xp = g_weapon_c; break;
        case kMenuProbeHit: g_probe_damage = 1.0f; break;
        case kMenuProbeKill: g_probe_damage = 1000.0f; break;
        default: break;
        }
    }
    const std::uint64_t shown = g_registry.revision() ^ (static_cast<std::uint64_t>(g_registry.active()) << 56);
    if (shown == g_menu_shown_revision) return;
    g_menu_shown_revision = shown;
    const orw::Handle active = g_registry.active();
    const char* hand = !g_verified ? "off on this disc"
                       : active == g_weapon_a ? "Test Rifle"
                       : active == g_weapon_b ? "Test Lobber"
                       : active == g_weapon_c ? (g_backend->showing_model() ? "Test Blaster (own model)" : "Test Blaster (Lancer look)")
                                              : "none";
    g_mod->menu_look(kMenuInfoHand, OPENRAC_DEVELOPER_MENU_INFO, hand);
    g_mod->menu_look(kMenuInfoA, OPENRAC_DEVELOPER_MENU_INFO, ammo_text(g_weapon_a).c_str());
    g_mod->menu_look(kMenuInfoB, OPENRAC_DEVELOPER_MENU_INFO, ammo_text(g_weapon_b).c_str());
    g_mod->menu_look(kMenuInfoLevelA, OPENRAC_DEVELOPER_MENU_INFO, level_text(g_weapon_a).c_str());
    g_mod->menu_look(kMenuInfoLevelB, OPENRAC_DEVELOPER_MENU_INFO, level_text(g_weapon_b).c_str());
    g_mod->menu_look(kMenuInfoC, OPENRAC_DEVELOPER_MENU_INFO, ammo_text(g_weapon_c).c_str());
    g_mod->menu_look(kMenuInfoLevelC, OPENRAC_DEVELOPER_MENU_INFO, level_text(g_weapon_c).c_str());
    g_mod->menu_look(kMenuInfoModel, OPENRAC_DEVELOPER_MENU_INFO,
                     g_registry.valid(g_weapon_c) && !g_registry.def(g_weapon_c)->model.empty() ? "copied" : "missing (see log)");
}

void make_menu(openrac::Mod& mod) {
    static const openrac_developer_menu_item items[] = {
        {"Test Rifle (Lancer look)", nullptr, kMenuA, "Put in hand"},
        {"Test Lobber (Gravity Bomb look)", nullptr, kMenuB, "Put in hand"},
        {"Test Blaster (RaC1 model, Lancer fire)", nullptr, kMenuC, "Put in hand"},
        {"Give the hand back (wrench)", nullptr, kMenuRelease, "Put in hand"},
        {"Refill both (free)", nullptr, kMenuRefill, "Ammo"},
        {"Buy Test Rifle ammo (10 bolts a round)", nullptr, kMenuBuyA, "Ammo"},
        {"Buy Test Lobber ammo (100 bolts a round)", nullptr, kMenuBuyB, "Ammo"},
        {"Test Rifle: XP to the next level", nullptr, kMenuXpA, "Experience (testing)"},
        {"Test Lobber: XP to the next level", nullptr, kMenuXpB, "Experience (testing)"},
        {"Test Blaster: XP to the next level", nullptr, kMenuXpC, "Experience (testing)"},
        {"In hand", nullptr, kMenuInfoHand, "State"},
        {"Test Rifle ammo", nullptr, kMenuInfoA, "State"},
        {"Test Lobber ammo", nullptr, kMenuInfoB, "State"},
        {"Test Rifle level", nullptr, kMenuInfoLevelA, "State"},
        {"Test Lobber level", nullptr, kMenuInfoLevelB, "State"},
        {"Test Blaster ammo", nullptr, kMenuInfoC, "State"},
        {"Test Blaster level", nullptr, kMenuInfoLevelC, "State"},
        {"Blaster model", nullptr, kMenuInfoModel, "State"},
        {"Hit the nearest creature (1 damage) as the held weapon", nullptr, kMenuProbeHit, "Hit probe (phase 4c)"},
        {"Kill the nearest creature (1000 damage) as the held weapon", nullptr, kMenuProbeKill, "Hit probe (phase 4c)"},
    };
    g_menu = mod.developer_menu("Custom weapons", items, sizeof items / sizeof items[0]);
    if (!g_menu) {
        log("this OpenRAC has no mod tabs in its menu: nothing can put the test weapons in hand");
        return;
    }
    for (std::uint32_t row : {kMenuInfoHand, kMenuInfoA, kMenuInfoB, kMenuInfoLevelA, kMenuInfoLevelB, kMenuInfoC, kMenuInfoModel, kMenuInfoLevelC}) {
        mod.menu_look(row, OPENRAC_DEVELOPER_MENU_INFO);
    }
    if (!g_verified) {
        for (std::uint32_t row : {kMenuA, kMenuB, kMenuC, kMenuRelease, kMenuRefill, kMenuBuyA, kMenuBuyB, kMenuXpA, kMenuXpB, kMenuXpC, kMenuProbeHit, kMenuProbeKill}) {
            mod.menu_look(row, OPENRAC_DEVELOPER_MENU_LOCKED);
        }
    }
    mod.on_tick_boundary([](std::uint32_t) { on_tick_boundary(); });
}

// Phase 4c-1 (docs/12-phase4c-plan.md): posts one hit to the nearest live creature with the
// hero's held moby (the hidden Lancer under the Blaster) as the attacker, as the Blaster mod will.
// The game should record the item in hand (33) as the hit's item, so the kill credit of Phase 4
// gives the death's XP to the bound weapon (its `kill:` line), or logs a `death:` line if not.
void probe_hit(float damage) {
    if (!g_mod->has_world()) {
        log("hit probe: this OpenRAC has no world calls");
        return;
    }
    openrac_pose hero{};
    if (!g_mod->hero_pose(hero)) {
        log("hit probe: no hero");
        return;
    }
    const std::uint32_t held = g_engine->held_moby();
    const int attacker = held != 0 ? g_mod->moby_slot_of(held) : -1;
    const int hero_slot = g_mod->figure_slot(-1);
    const openrac_moby* best = nullptr;
    float best_d2 = 0.0f;
    const std::vector<openrac_moby> mobys = g_mod->moby_list();
    for (const openrac_moby& m : mobys) {
        if (!(m.flags & OPENRAC_MOBY_CREATURE) || (m.flags & OPENRAC_MOBY_DEAD) || m.state >= 0x80) continue;
        if (m.slot == hero_slot || m.slot == attacker) continue;
        const float dx = m.position[0] - hero.position[0], dy = m.position[1] - hero.position[1],
                    dz = m.position[2] - hero.position[2];
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (!best || d2 < best_d2) best = &m, best_d2 = d2;
    }
    if (!best) {
        log("hit probe: no live creature in the level");
        return;
    }
    openrac_hit hit{};
    hit.victim = best->slot;
    hit.attacker = attacker;
    hit.mask = 0x10001u;
    hit.damage = damage;
    for (int i = 0; i < 3; ++i) {
        hit.position[i] = best->position[i];
        hit.velocity[i] = 0.0f;
    }
    const bool ok = g_mod->moby_hit(hit);
    char line[240];
    std::snprintf(line, sizeof line,
                  "hit probe: %.0f damage to slot %d (class %d, %.1f away) from the held moby (slot %d, hand %d, mask 0x%X): %s",
                  damage, best->slot, best->oclass, std::sqrt(best_d2), attacker, g_engine->hand(), hit.mask,
                  ok ? "posted" : "refused");
    log(line);
}

void read_menu_requests() {
    if (g_probe_damage > 0.0f) {
        const float damage = g_probe_damage;
        g_probe_damage = 0.0f;
        probe_hit(damage);
    }
    if (g_menu_refill) {
        g_menu_refill = false;
        for (orw::Handle h : {g_weapon_a, g_weapon_b, g_weapon_c}) {
            if (g_registry.valid(h) && g_registry.state(h)->owned) g_registry.set_ammo(h, g_registry.max_ammo(h));
        }
        log("refilled the test weapons");
    }
    if (g_menu_buy != orw::kNoWeapon) {
        const orw::Handle h = g_menu_buy;
        g_menu_buy = orw::kNoWeapon;
        if (g_registry.valid(h)) {
            if (g_debug_grant && !g_registry.state(h)->owned) g_registry.grant(h);
            const int bolts = g_mod->has_world() ? g_mod->bolts(0) : 0;
            std::int32_t rounds = 0, cost = 0;
            const orw::Result r = g_registry.buy_ammo(h, bolts, &rounds, &cost);
            if (cost > 0) g_mod->bolts(-cost);
            log("buy ammo for " + g_registry.def(h)->id + " with " + std::to_string(bolts) + " bolts: " +
                std::to_string(rounds) + " rounds for " + std::to_string(cost) + " bolts (" + orw::to_string(r) +
                "), now " + ammo_text(h));
        }
    }
    if (g_menu_xp != orw::kNoWeapon) {
        const orw::Handle h = g_menu_xp;
        g_menu_xp = orw::kNoWeapon;
        if (g_registry.valid(h)) {
            if (g_debug_grant && !g_registry.state(h)->owned) g_registry.grant(h);
            std::uint32_t into = 0, span = 0;
            g_registry.level_progress(h, &into, &span);
            if (span == 0) {
                log(g_registry.def(h)->id + " is at its last level");
            } else {
                const orw::Result r = g_registry.add_xp(h, span - into);
                log("test XP for " + g_registry.def(h)->id + ": +" + std::to_string(span - into) + " (" +
                    orw::to_string(r) + "), now " + level_text(h));
            }
        }
    }
    if (g_menu_request) {
        g_menu_request = false;
        bind(g_menu_want);
    }
}

void on_tick() {
    g_registry.tick(g_disc->tick_seconds);
    if (!g_backend->ready()) return;
    read_menu_requests();
    g_backend->tick(g_registry);
    make_hud_snapshot();
    store_save_data();
}

void on_pad(int port, std::uint8_t* report, int size) {
    if (port != 0 || size < 12) return;
    const std::uint16_t buttons = static_cast<std::uint16_t>(report[0] | (report[1] << 8));

    // Hold fire up while the custom weapon in hand is cooling down or out of ammo.
    if (g_backend->fire_blocked(g_registry)) {
        const std::uint16_t released = buttons | kPadCircle;
        report[0] = static_cast<std::uint8_t>(released & 0xFF);
        report[1] = static_cast<std::uint8_t>(released >> 8);
        report[kCirclePressure] = 0;
    }
}

void on_game_changed() {
    // A save was loaded or a new game started: its sidecar holds this mod's state for it.
    const std::vector<std::uint8_t> data = g_mod->save_data();
    if (data.empty()) {
        g_registry.reset();
        log("new game or a save without custom weapon data: state reset");
    } else {
        const orw::Result r = g_registry.load(data);
        log("custom weapon state loaded from the save (" + std::to_string(data.size()) + " bytes): " +
            orw::to_string(r));
        if (r != orw::Result::Ok) g_registry.reset();
    }
    g_saved_revision = g_registry.revision();
    g_backend->reset();
}

void load(openrac::Mod& mod) {
    if (mod.game() != "rac2") throw openrac::Error("openrac-weapons is for Ratchet & Clank: Going Commando");
    g_disc = r2::find_disc(mod.version());
    if (g_disc == nullptr) throw openrac::Error("unknown Going Commando disc: " + std::string(mod.version()));
    g_mod = &mod;

    const bool verified = disc_verified(g_disc->version);
    g_verified = verified;
    g_engine = std::make_unique<r2::SdkEngine>(mod, *g_disc, kLogPrefix);
    g_backend = std::make_unique<r2::ProxyBackend>(*g_engine, verified, verified ? "rac2-proxy" : "rac2-off");

    register_test_weapons();
    g_registry.observe([](orw::Event e, orw::Handle h) {
        if (e != orw::Event::LevelUp) return;
        g_level_up_ticks = 120;
        log(g_registry.def(h)->id + " reached level " + std::to_string(g_registry.state(h)->level) + ": " +
            ammo_text(h));
    });

    g_debug_grant = mod.setting<bool>("debug_grant");
    g_hud = mod.setting<bool>("hud");
    apply_model_placement();
    apply_hide_mode();
    if (mod.has_settings_set()) {
        mod.on_settings([] {
            g_hud = g_mod->setting<bool>("hud");
            g_debug_grant = g_mod->setting<bool>("debug_grant");
            apply_model_placement();
            apply_hide_mode();
        });
    }

    namespace h = openrac::rac2;
    // Taken for its original: the backend equips through it (SdkEngine::equip).
    mod.hook<h::Item_Equip>([](auto original, std::int32_t id) { return original(id); });
    mod.hook<h::Weapon_TakeAmmo>([](auto original, std::int32_t item, std::int32_t amount) {
        g_backend->before_take_ammo(g_registry, item);
        const std::int32_t result = original(item, amount);
        g_backend->after_take_ammo(g_registry, item);
        return result;
    });
    mod.hook<h::Weapon_LevelUp>([](auto original, std::int32_t item) {
        if (g_backend->block_level_up(g_registry, item)) {
            g_engine->log("level-up of " + std::to_string(item) + " blocked (custom weapon in hand)");
            return;
        }
        original(item);
    });
    mod.hook<h::Save_Serialize>([](auto original, std::uint32_t output) {
        // The game's save never holds the borrowed id's bytes; the sidecar holds the weapons.
        store_save_data();
        g_backend->before_game_save(g_registry);
        original(output);
        g_backend->after_game_save(g_registry);
    });
    mod.hook<h::Moby_RecordDeath>([](auto original, std::uint32_t moby, std::int32_t a, std::int32_t b) {
        // A kill's experience goes to the custom weapon that made it (docs/07-phase4-plan.md).
        g_backend->before_record_death(moby);
        original(moby, a, b);
        g_backend->after_record_death(g_registry);
    });
    // The shots in flight, so a bomb that lands after a switch still credits its weapon.
    const bool shots = mod.on_weapon_fire([](void*, const openrac_weapon_shot* shot) {
        const bool has_moby = shot->slot >= 0 && shot->serial != 0 && !(shot->flags & OPENRAC_WEAPON_SHOT_ROUNDS);
        g_backend->shot_fired(g_registry, shot->item, shot->serial, has_moby);
    }) && mod.on_shot_end([](void*, const openrac_shot_end* end) {
        g_backend->shot_ended(g_registry, end->serial, end->item, end->reason);
    });
    if (!shots) log("this OpenRAC tells no shots: a bomb that lands after a switch counts for the real weapon");
    if (!mod.on_overlay([](void*, const openrac_overlay* o) { draw_hud(o); })) {
        log("this OpenRAC has no overlay: the HUD is off (the menu shows ammo and XP)");
    }
    mod.hook<h::Level_Load>([](auto original, std::int32_t a, std::int32_t b) {
        const std::int32_t result = original(a, b);
        g_backend->level_loaded();
        return result;
    });

    mod.on_frame([] { on_tick(); });
    mod.on_pad([](int port, std::uint8_t* report, int size) { on_pad(port, report, size); });
    make_menu(mod);
    // Phase 4c-1: what the game's own hits look like (the Lancer's mask, damage and attacker), to
    // copy rather than guess. on_moby_hit is one mod's, so it is asked for only when turned on.
    if (mod.setting<bool>("log_hits")) {
        try {
            mod.on_moby_hit([](void*, const openrac_hit* hit) -> int {
                if (g_hits_logged >= 200 || hit->attacker < 0) return 0;
                const std::uint32_t held = g_engine->held_moby();
                const int held_slot = held != 0 ? g_mod->moby_slot_of(held) : -1;
                ++g_hits_logged;
                char line[220];
                std::snprintf(line, sizeof line,
                              "game hit: victim %d, attacker %d%s, mask 0x%X, damage %.2f, hand %d (%d of 200 logged)",
                              hit->victim, hit->attacker, hit->attacker == held_slot ? " (the held weapon)" : "",
                              hit->mask, hit->damage, g_engine->hand(), g_hits_logged);
                log(line);
                return 0;
            });
            log("game hits are logged (setting log_hits)");
        } catch (const std::exception& e) {
            log(std::string("game hits cannot be logged: ") + e.what());
        }
    }
    if (mod.has_save_data()) {
        mod.on_save_data([] { on_game_changed(); });
    } else {
        log("this OpenRAC keeps no mod save data: custom weapon state lasts until the game closes");
    }
    if (mod.has_services()) {
        mod.on_mods_loaded([] {
            g_registry.close();
            log("registration closed: " + std::to_string(g_registry.size()) + " weapons");
        });
    } else {
        g_registry.close();
    }

    if (verified) {
        log(std::string("loaded on ") + g_disc->version + ": proxy id " +
            std::to_string(r2::ProxyBackend::kProxyId) + "; the test weapons are in OpenRAC's menu, tab Custom weapons");
    } else {
        log(std::string("loaded on ") + g_disc->version +
            ": this disc's borrowed id is not verified yet, so custom weapons are off");
    }
}

}  // namespace

OPENRAC_MOD_CPP("openrac-weapons", "0.6.0", load)
