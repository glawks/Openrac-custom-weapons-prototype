// What the RaC2 proxy backend needs from the game, as a small interface.
//
// The backend's logic (src/backend/rac2/proxy_backend.cpp) only talks to this, so it builds and
// is unit-tested on the host with a fake (tests/proxy_backend_test.cpp). The real one,
// SdkEngine (sdk_engine.hpp), reads and writes game memory through the OpenRAC SDK.
#pragma once

#include <cstdint>
#include <string>

namespace orw::rac2 {

class Engine {
public:
    virtual ~Engine() = default;

    // The level loaded now, or a negative value in the front end / between levels.
    virtual int level() const = 0;
    // The item id in the hero's hand (hero +0x1248). 0 means an empty hand.
    virtual int hand() const = 0;
    // The class of the moby the hero holds (hero +0x1220, moby +0xAA), or -1 for none.
    virtual int held_class() const = 0;

    // Whether item `id`'s record row is reachable now (the level program is loaded).
    virtual bool row_ready(int id) const = 0;
    // The record table by row index (0..kRecordRows-1), not by item: rows 0..55 are the items'
    // first versions (row == id) and +0x4A links each to its next version's row.
    virtual std::uint32_t table_u32(int row, std::uint32_t offset) const = 0;
    virtual std::uint16_t table_u16(int row, std::uint32_t offset) const = 0;
    // Copies the whole 0xE0-byte table row `row` over item `to`'s current row.
    virtual void copy_table_row(int row, int to) = 0;
    // Item `id`'s current row (as the game reads it).
    virtual std::uint32_t row_u32(int id, std::uint32_t offset) const = 0;
    virtual void set_row_u32(int id, std::uint32_t offset, std::uint32_t value) = 0;
    virtual void set_row_u16(int id, std::uint32_t offset, std::uint16_t value) = 0;

    // What the hero has in each equipment slot (0 the hand; saved with the game, chunk 32).
    virtual int equip_slot(int slot) const = 0;
    virtual void set_equip_slot(int slot, int id) = 0;

    // The per-item arrays.
    virtual bool owned(int id) const = 0;
    virtual void set_owned(int id, bool owned) = 0;
    virtual std::int32_t ammo(int id) const = 0;
    virtual void set_ammo(int id, std::int32_t ammo) = 0;
    virtual std::int32_t xp(int id) const = 0;
    virtual void set_xp(int id, std::int32_t xp) = 0;

    // The game's Item_Equip: asks the hero's update to put `id` in hand. Returns 1 when a request
    // was made (0 while a cutscene runs, or the item's class is not loaded and cannot be now).
    virtual int equip(int id) = 0;

    // ---- props: a mod's own model in the hero's hand (since phase 4b) ----

    // Counts level loads (and deaths): props go with each, so a new value means make them again.
    virtual std::uint32_t loads() const = 0;
    // The held moby's address (hero +0x1220), 0 for none: a new one means attach again.
    virtual std::uint32_t held_moby() const = 0;
    // A prop of mesh `path` (in the mod's folder): its id, or a value below 0.
    virtual int prop_create(const std::string& path) = 0;
    // Fixes the prop to the hero's hand attach point, times `offset` (4 by 4, column-major).
    virtual bool prop_attach_hand(int prop, const float offset[16]) = 0;
    virtual void prop_hide(int prop, bool hidden) = 0;
    // Where the prop was drawn last (4 by 4, column-major, model to world); false if not known.
    virtual bool prop_frame(int prop, float out[16]) const {
        (void)prop;
        (void)out;
        return false;
    }
    // Poses a skinned prop at `seconds` into its animation `clip`.
    virtual bool prop_animate(int prop, int clip, float seconds, bool loop) {
        (void)prop, (void)clip, (void)seconds, (void)loop;
        return false;
    }
    // ---- quick select (phase 5) ----
    // The quick select's 8 slots (save chunk 13): item ids, 0 empty.
    static constexpr int kQuickSlots = 8;
    virtual int quick_slot(int slot) const {
        (void)slot;
        return 0;
    }
    virtual void set_quick_slot(int slot, int id) { (void)slot, (void)id; }
    // The quick select slot the wheel last closed on (0..7), -1 when not known on this disc.
    virtual int wheel_selection() const { return -1; }
    // Changes each time the wheel closes (D_001B18F8, EQS's kWheelCloseFrame); -1 when not known.
    virtual int wheel_close_stamp() const { return -1; }
    // The wheel's picture cache (D_00255170 on NTSC-U v1.01, weapon_menu_init_slots fills it from
    // each slot's row +0x3C): slot `slot`'s item and icon. False when not known or not set up.
    virtual bool quick_icon(int slot, int* item, std::uint32_t* icon) const {
        (void)slot, (void)item, (void)icon;
        return false;
    }
    virtual void set_quick_icon(int slot, std::uint32_t icon) { (void)slot, (void)icon; }
    // 0.21.0: a whole cache entry (icon, state 0, item), as the Quick Select editor's
    // AddMenuItemToRing writes it: while the editor is open the cache is its ring, and the game
    // copies it back into the slots when the editor closes. False when not known.
    virtual bool set_quick_entry(int slot, int item, std::uint32_t icon) {
        (void)slot, (void)item, (void)icon;
        return false;
    }
    // The item held before the one in hand (D_001A7A04, saved; RACRL's session.h swaps it too),
    // -1 when not known on this disc.
    virtual int last_held() const { return -1; }
    virtual void set_last_held(int id) { (void)id; }
    // Hides (or shows again) the game's held moby.
    virtual bool hide_held(bool hidden) = 0;

    // ---- diagnostics (0.5.4) ----

    // A dying moby's damage record (its pvars' first pointer, when +0x34 has 0x20): the item its
    // last hit credits (byte +0x17, what Moby_RecordDeath gives the experience to; 255 none) and
    // the class of the moby that hit it (+0x18, -1 when cleared). -1 / -1 with no record.
    virtual int death_record_item(std::uint32_t moby, int* attacker_class) const {
        (void)moby;
        if (attacker_class) *attacker_class = -1;
        return -1;
    }

    virtual void log(const std::string& line) = 0;
};

}  // namespace orw::rac2
