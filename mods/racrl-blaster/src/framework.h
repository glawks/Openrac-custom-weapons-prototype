// SPDX-License-Identifier: GPL-3.0-or-later
// Port to openrac-weapons (glawks, Dec 2026). Replaces RACRL's registry.h, catalog.h,
// icons.h, grid.h, pages.h, vendor.h and session.h: the item, its row, menus, vendor and save
// now belong to the framework, reached only through its service (openrac-weapons/service.h).
// The names the weapon files use (binding_for, primary, ITEM, registry) keep their meaning.
#include <stddef.h>
#include <openrac-weapons/service.h>

typedef struct {
    const char *key, *title, *description, *successor;
    int source, capacity, initial, pickup, rate, damage_quarters;
    int (*trigger)(Blaster *, int);
} Definition;
typedef struct {
    const Definition *def;
    int slot, rig;
    int live;
} Binding;
// RACRL's logical definition, unchanged apart from the fields only its item row used.
static const Definition original = {
    .key = "rac1.blaster",
    .title = "Blaster",
    .description = "Rapid-fire energy bolts with short-range homing.",
    .successor = "rac1.gold_blaster", // metadata only, no upgrade registered
    .source = SOURCE_BLASTER,
    .capacity = 200,
    .initial = 100,
    .pickup = 25,
    .rate = 10,
    .damage_quarters = 1,
    .trigger = trigger};

// The framework shows every custom weapon through its borrowed id 33 (Phase 1 cleared it on all
// three discs; RACRL's 15 was ruled unsafe). The look is the Gravity Bomb (42), whose row and hand
// rig (class 3299) RACRL already copied into its own item, so the held moby is the same.
enum { PROXY_ITEM = 33, LOOK_ITEM = 42, LOOK_RIG = 3299 };
static Binding primary = {.def = &original, .slot = PROXY_ITEM, .rig = LOOK_RIG};
#define ITEM (primary.slot)

// gc_damage.h resolves a shot's source token to the item it credits through this list.
static struct {
    int used;
    struct {
        int source, slot;
    } list[1];
} registry = {1, {{SOURCE_BLASTER, PROXY_ITEM}}};

static const orw_service_v1 *orw;
static uint32_t weapon; // the framework's handle, 0 before registration
static orw_weapon_info orw_state;
static int orw_held, orw_seen; // the fire button, from the framework's trigger callback

static Binding *binding_for(int id) {
    return id == ITEM && primary.live ? &primary : NULL;
}
// Called by openrac-weapons each tick the weapon is in hand. It masks Circle before any other
// mod's pad callback sees it, so the button state comes from here, not from our own on_pad.
static void on_trigger(void *unused, const orw_trigger *t) {
    (void)unused;
    orw_held = t->held;
    orw_seen = ticks;
}
static void refresh_state(void) {
    orw_state.size = sizeof orw_state;
    if (!weapon || orw->info(weapon, &orw_state) != ORW_OK) {
        orw_weapon_info none = {0};
        none.size = sizeof none;
        orw_state = none;
    }
}
// Port 0.2.0: RACRL's own icon (its key and hud_icon picture), installed with its icons.h after
// each level load (the icon tables are the level's) and handed to the framework, which shows it
// in the weapon's quick select slot and HUD. Needs openrac-weapons 0.13.0 (set_icon).
enum { ICON_KEY = 61515 };
static int icon_present(int key) {
    unsigned hp = api->relocate_data(0x1b1888);
    unsigned g = I(hp), elem = I(hp + 4);
    if (!valid(g) || !valid(elem))
        return 0;
    int n = H(g);
    for (int i = 0; i < n && i < 256; i++) {
        int id = H(elem + i * 8);
        if (id == key)
            return 1;
        if (id == 65535)
            break;
    }
    return 0;
}
static void keep_icon(unsigned loads) {
    static unsigned done = ~0u;
    static int portrait = -1;
    if (!weapon || done == loads ||
        orw->size < offsetof(orw_service_v1, set_icon) + sizeof orw->set_icon || !orw->set_icon)
        return;
    done = loads;
    int ok = icon_present(ICON_KEY) || install_icon(ICON_KEY, hud_icon, &portrait);
    int rc = orw->set_icon(weapon, ok ? ICON_KEY : 0);
    INFO("icon %d %s (framework rc=%d)", ICON_KEY, ok ? "installed" : "not installed", rc);
}
static void find_framework(void *unused) {
    (void)unused;
    openrac_service s = {.size = sizeof s};
    if (api->service_find(self, ORW_SERVICE_NAME, ORW_SERVICE_VERSION, &s) != OPENRAC_OK ||
        !s.table || s.table_size < sizeof(orw_service_v1)) {
        api->fail(self, "openrac-weapons 0.8.0 or later is needed (service " ORW_SERVICE_NAME
                        " not found).");
        return;
    }
    orw = (const orw_service_v1 *)s.table;
    // Levels: RACRL has none of its own; these mirror our earlier Blaster so XP shows progress.
    orw_weapon_desc d = {.size = sizeof d,
                         .owner = "racrl-blaster",
                         .id = "racrl-blaster/blaster",
                         .name = original.title,
                         .description = original.description,
                         .look = LOOK_ITEM,
                         .max_ammo = original.capacity,
                         .starting_ammo = original.initial,
                         .cooldown_seconds = 0, // RACRL's trigger keeps its own cadence
                         .flags = ORW_FIRE_CUSTOM,
                         .level_count = 3,
                         .level_xp = {3000, 9000},
                         .level_max_ammo = {200, 250, 300},
                         .ammo_price = 5};
    int rc = orw->register_weapon(&d, on_trigger, NULL, &weapon);
    if (rc != ORW_OK) {
        weapon = 0;
        INFO("registration refused by openrac-weapons (rc=%d)", rc);
        return;
    }
    primary.live = 1;
    INFO("registered key=%s id=%s handle=%u slot=%d look=%d", original.key, d.id, weapon, ITEM,
         LOOK_ITEM);
}
