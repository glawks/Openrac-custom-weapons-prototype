// SPDX-License-Identifier: GPL-3.0-or-later
// Developer edition of RACRL Expanded Arsenal. One C translation unit.
// Ported to openrac-weapons by glawks (Dec 2026); every change is listed in CHANGES.md.
// The local headers intentionally share private state. Maintain include order.
#include <openrac/games/rac2.h>
extern int strcmp(const char *, const char *);
extern size_t strlen(const char *); // Port: assets.h
extern int sprintf(char *, const char *, ...);
#ifndef _MSC_VER
int _fltused = 0; // Port: the MSVC runtime defines it when the mod is built with CMake.
#endif
static const openrac_api *api;
static openrac_mod *self;
static int ticks;
// Set to 1 for verbose SDK logging while adapting the binding.
enum { TRACE_BLASTER = 0 };
#define MESSAGE(level, ...)                                                                        \
    do {                                                                                           \
        char msg[768];                                                                             \
        sprintf(msg, __VA_ARGS__);                                                                 \
        api->log(self, level, msg);                                                                \
    } while (0)
#define LOG(...)                                                                                   \
    do {                                                                                           \
        if (TRACE_BLASTER)                                                                         \
            MESSAGE(OPENRAC_LOG_DEBUG, __VA_ARGS__);                                               \
    } while (0)
#define INFO(...) MESSAGE(OPENRAC_LOG_INFO, __VA_ARGS__)
static int fail(const char *reason) {
    api->fail(self, reason);
    return 1;
}

// GC US guest addresses. See registry.h for the pinned item layout.
#define B(x) OPENRAC_GREF(api, uint8_t, (x))
#define H(x) OPENRAC_GREF(api, uint16_t, (x))
#define I(x) OPENRAC_GREF(api, int32_t, (x))
#define F(x) OPENRAC_GREF(api, float, (x))
#define ROW(i) B(0x139568 + (i))
#define OWN(i) B(0x1a7af8 + (i))
#define AMMO(i) I(0x139688 + 4 * (i))
#define HAND I(0x189e20 + 0x1248)
#define HERO ((unsigned)I(0x18c0b0))
#define XP(i) I(0x139868 + 4 * (i))
extern double sqrt(double), sin(double), cos(double), asin(double), atan2(double, double);
#include "blaster.h"
#include "assets.h"
static openrac_rac2_Moby_GetHitMessage get;
static openrac_rac2_Moby_RecordDeath death;
static int (*material)(void);
static int (*coll)(int, int, int, int, int);
static unsigned base, end, result;
static int active, selected, held;
static Blaster b; // Synced from the native row before trigger() runs.
static Shot shots[COUNT];
static V camera;
static int valid(unsigned a) {
    return a >= 0x100000 && a < 0x1ffff00 && !(a & 3);
}
#include "icons.h"     // RACRL's, unchanged (port 0.2.0: the wheel and HUD icon)
#include "framework.h" // Port: replaces registry.h, vendor.h, grid.h, session.h

#include "gc_world.h"
#include "blaster_target.h"
#include "gc_damage.h"
static void release_hand(void);
static void isolate_hand(unsigned);
#include "presentation.h"
#include "feedback.h"

#include "blaster_play.h"

#include "voices.h"
#include "equipment.h"
static void frame(void *unused) {
    openrac_play_status st = {.size = sizeof st};
    api->play_status(&st);
    active = st.phase == OPENRAC_PLAY_PLAYING; // Port 0.1.3: every planet, not only 1 and 4
    static unsigned loads;

    presentation_load(st.loads, st.level, st.phase);
    if (prop >= 0)
        allocate_world(st.loads);
    if (!active) {
        stop_fire();
        held = 0;
        return;
    }
    if (loads != st.loads) {
        flash_at = -100;
        for (int j = 0; j < PARTICLES; j++)
            sparks[j].life = 0;
        loads = st.loads;
        lease.object = 0;
        wait_release = 0;
        for (int j = 0; j < COUNT; j++)
            shots[j].life = 0;
        for (int j = 0; j < 32; j++)
            receipts[j].m = kills[j].m = 0;
        selected = 0;
    }
    keep_icon(st.loads); // Port 0.2.0
    ticks++;
    base = I(api->relocate_data(0x1b1b5c));
    end = I(api->relocate_data(0x1b1b64));
    result = api->relocate_data(0x1baf80);
    if (!valid(base) || end <= base || end > 0x2000000 || !valid(result) || !valid(HERO))
        return;
    openrac_pose ps = {.size = sizeof ps};
    float cam[3];
    if (api->hero_pose(&ps) || api->camera_position(cam))
        return;
    // Port: openrac-weapons owns the item. Nothing is bound here; give the weapon from
    // the framework's menu. Ammo and ownership come from the framework.
    if (!primary.live || prop < 0) {
        if (ticks == 1 || ticks == 90)
            INFO("refused level=%d load=%d prop=%d live=%d", st.level, st.loads, prop,
                 primary.live);
        active = 0;
        return;
    }
    refresh_state();
    b.ammo = orw_state.ammo;
    // The trigger callback runs only while the weapon is in hand.
    held = orw_held && ticks - orw_seen <= 2;

    camera = (V){cam[0], cam[1], cam[2]};
    inspect();
    Binding *held_binding = binding_for(HAND);
    int pointing = held_binding && orw_state.owned && orw_state.in_hand;
    if (pointing != selected) {
        if (!pointing) {
            restore();
            if (held)
                wait_release = 1;
        } else
            b.draw = 7;
        selected = pointing;
        b.frames = 0;
        INFO("Blaster selected=%d, ammo=%d, XP=%u, level=%u", selected, b.ammo, orw_state.xp,
         orw_state.level);
    }
    for (int j = 0; j < COUNT; j++)
        if (shots[j].life)
            step(&shots[j]);
    int ready = selected && HAND == ITEM && ps.health > 0;
    if (!ready)
        b.frames = 0;
    if (!selected)
        flash_at = -100;
    int id = (held_binding ? held_binding : &primary)->def->trigger(&b, held && ready);
    // Port: each shot takes its round through the framework (it keeps the ammo and the save).
    if (id > 0) {
        int rc = orw->shoot(weapon);
        if (rc != ORW_OK) {
            LOG("shoot_refused t=%d id=%d rc=%d\n", ticks, id, rc);
            id = 0;
        }
    }
    present(ready, id > 0);
    socket_key = animation_key;
    if (hidden)
        read_grip(&muzzle);
    if (ready && (b.ammo || id))
        target_and_fire(id, &ps);
    else
        preview.slot = -1;
    world_effects();
    blaster_sounds(ready, id, held, b.ammo);
}
static void overlay(void *user, const openrac_overlay *o) {
    if (!active || ticks < 100 || o->phase != OPENRAC_OVERLAY_PLAYING)
        return;
    feedback(o);
}
OPENRAC_MOD_DEFINE("racrl-blaster", "0.2.0")
OPENRAC_MOD_EXPORT int openrac_mod_load(const openrac_api *a, openrac_mod *m) {
    self = m;
    api = a;
    if (strcmp(a->game, "rac2") || strcmp(a->version, "ntsc"))
        return fail("Expected GC NTSC.");
    if (!prepare_assets())
        return 1;
    coll = (int (*)(int, int, int, int, int))api->function("func_002761F8");
    joint_world = (void (*)(unsigned, int, unsigned))api->function("func_0029FC20");
    material = (int (*)(void))api->function("func_00278E78");
    if (!coll || !material || !joint_world)
        return fail("Missing required NTSC guest functions.");
    load_voices();
    for (int i = 0; i < 4; i++)
        if (sounds[i] < 0)
            return fail("Cannot load a local RAC1 cue.");
    if (!load_feedback())
        return fail("Cannot create reticle.");
    INFO("Prepared RAC1 assets. Developer test only. Use a disposable save.");
    // Port: the save, item colour, vendor and ammo hooks and on_pad are gone (framework.h).
    return a->on_mods_loaded(m, find_framework, NULL) ||
           OPENRAC_RAC2_HOOK(a, m, Moby_GetHitMessage, read_hit, &get) ||
           OPENRAC_RAC2_HOOK(a, m, Moby_RecordDeath, died, &death) ||
           a->on_overlay_phases(m, overlay, NULL, OPENRAC_OVERLAY_PLAYING | OPENRAC_OVERLAY_MENU) ||
           a->on_frame(m, frame, NULL);
}
