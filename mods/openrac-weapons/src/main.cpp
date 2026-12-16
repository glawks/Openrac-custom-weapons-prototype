// openrac-weapons, Phase 3 prototype (docs/05-phase3-plan.md).
//
// The core registry (src/core) plus the RaC2 proxy backend (src/backend/rac2): two test weapons,
// each with its own ammo and cooldown, shown through the one borrowed item id 33. A tab of its own
// in OpenRAC's menu ("Custom weapons") puts either in hand; the Phase 5 test UI replaces it.
//
// Runs on all three discs (NTSC-U v1.01, PAL, NTSC-U v2.00): each one's borrowed id passed the
// runtime check (docs/04-probe-results.md). A disc not in kVerifiedDiscs loads with weapons off.
#include "openrac/games/rac2.hpp"
#include "openrac/mod.hpp"

#include "backend/rac2/discs.hpp"
#include "backend/rac2/proxy_backend.hpp"
#include "backend/rac2/sdk_engine.hpp"
#include "core/registry.hpp"

#include <cstdint>
#include <cstring>
#include <memory>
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

bool g_debug_grant = true;
bool g_verified = false;

// The mod's tab in OpenRAC's menu. Presses reach the mod at the tick boundary after the menu
// closes (the menu pauses the game); the tick then carries them out.
enum MenuAction : std::uint32_t {
    kMenuA = 1,
    kMenuB,
    kMenuRelease,
    kMenuRefill,
    kMenuInfoHand,
    kMenuInfoA,
    kMenuInfoB,
};
bool g_menu = false;
bool g_menu_request = false;
orw::Handle g_menu_want = orw::kNoWeapon;
bool g_menu_refill = false;
std::uint64_t g_menu_shown_revision = ~0ull;
std::uint64_t g_saved_revision = ~0ull;

void log(const std::string& line) { g_mod->info(kLogPrefix + line); }

bool disc_verified(const char* version) {
    for (const char* v : kVerifiedDiscs) {
        if (std::strcmp(v, version) == 0) return true;
    }
    return false;
}

void register_test_weapons() {
    orw::WeaponDef a;
    a.id = "openrac-weapons/test-a";
    a.name = "Test Weapon A";
    a.description = "Phase 3 test: Lancer look, 120 rounds, 0.15 s between shots.";
    a.presentation = 30;
    a.max_ammo = 120;
    a.starting_ammo = 120;
    a.cooldown_seconds = 0.15f;
    a.flags = orw::kFlagDryFire;  // holdable when empty, as the game's own weapons are

    orw::WeaponDef b;
    b.id = "openrac-weapons/test-b";
    b.name = "Test Weapon B";
    b.description = "Phase 3 test: Gravity Bomb look, 12 rounds, 1 s between shots.";
    b.presentation = 42;
    b.max_ammo = 12;
    b.starting_ammo = 12;
    b.cooldown_seconds = 1.0f;
    b.flags = orw::kFlagDryFire;

    for (auto [def, out] : {std::pair{&a, &g_weapon_a}, std::pair{&b, &g_weapon_b}}) {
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
    if (!st->owned) return "not owned";
    return std::to_string(st->ammo) + "/" + std::to_string(g_registry.def(h)->max_ammo);
}

// At the tick boundary: take the menu's presses, and refresh the rows that show state.
void on_tick_boundary() {
    if (!g_menu) return;
    std::uint32_t action;
    while ((action = g_mod->take_developer_menu_action()) != 0) {
        switch (action) {
        case kMenuA: g_menu_want = g_weapon_a, g_menu_request = true; break;
        case kMenuB: g_menu_want = g_weapon_b, g_menu_request = true; break;
        case kMenuRelease: g_menu_want = orw::kNoWeapon, g_menu_request = true; break;
        case kMenuRefill: g_menu_refill = true; break;
        default: break;
        }
    }
    const std::uint64_t shown = g_registry.revision() ^ (static_cast<std::uint64_t>(g_registry.active()) << 56);
    if (shown == g_menu_shown_revision) return;
    g_menu_shown_revision = shown;
    const orw::Handle active = g_registry.active();
    const char* hand = !g_verified ? "off on this disc"
                       : active == g_weapon_a ? "Test weapon A"
                       : active == g_weapon_b ? "Test weapon B" : "none";
    g_mod->menu_look(kMenuInfoHand, OPENRAC_DEVELOPER_MENU_INFO, hand);
    g_mod->menu_look(kMenuInfoA, OPENRAC_DEVELOPER_MENU_INFO, ammo_text(g_weapon_a).c_str());
    g_mod->menu_look(kMenuInfoB, OPENRAC_DEVELOPER_MENU_INFO, ammo_text(g_weapon_b).c_str());
}

void make_menu(openrac::Mod& mod) {
    static const openrac_developer_menu_item items[] = {
        {"Test weapon A (Lancer look)", nullptr, kMenuA, "Put in hand"},
        {"Test weapon B (Gravity Bomb look)", nullptr, kMenuB, "Put in hand"},
        {"Give the hand back (wrench)", nullptr, kMenuRelease, "Put in hand"},
        {"Refill both", nullptr, kMenuRefill, "Ammo"},
        {"In hand", nullptr, kMenuInfoHand, "State"},
        {"Test weapon A ammo", nullptr, kMenuInfoA, "State"},
        {"Test weapon B ammo", nullptr, kMenuInfoB, "State"},
    };
    g_menu = mod.developer_menu("Custom weapons", items, sizeof items / sizeof items[0]);
    if (!g_menu) {
        log("this OpenRAC has no mod tabs in its menu: nothing can put the test weapons in hand");
        return;
    }
    for (std::uint32_t row : {kMenuInfoHand, kMenuInfoA, kMenuInfoB}) mod.menu_look(row, OPENRAC_DEVELOPER_MENU_INFO);
    if (!g_verified) {
        for (std::uint32_t row : {kMenuA, kMenuB, kMenuRelease, kMenuRefill}) {
            mod.menu_look(row, OPENRAC_DEVELOPER_MENU_LOCKED);
        }
    }
    mod.on_tick_boundary([](std::uint32_t) { on_tick_boundary(); });
}

void read_menu_requests() {
    if (g_menu_refill) {
        g_menu_refill = false;
        for (orw::Handle h : {g_weapon_a, g_weapon_b}) {
            if (g_registry.state(h)->owned) g_registry.set_ammo(h, g_registry.def(h)->max_ammo);
        }
        log("refilled the test weapons");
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

    g_debug_grant = mod.setting<bool>("debug_grant");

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
    mod.hook<h::Level_Load>([](auto original, std::int32_t a, std::int32_t b) {
        const std::int32_t result = original(a, b);
        g_backend->level_loaded();
        return result;
    });

    mod.on_frame([] { on_tick(); });
    mod.on_pad([](int port, std::uint8_t* report, int size) { on_pad(port, report, size); });
    make_menu(mod);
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

OPENRAC_MOD_CPP("openrac-weapons", "0.3.4", load)
