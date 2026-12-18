// What the custom weapon prototype reads and writes of Going Commando on each disc OpenRAC plays.
//
// Every address is the release's own (openrac_api.version "ntsc" = USA v1.01, "pal" = Europe
// v1.00, "ntsc2" = USA v2.00). Sources, each checked against the others:
//   - rac2-decomp (pinned c1fb0816) names the v1.01 symbols;
//   - OpenRAC port/game/rac2-{pal,ntsc2}/release/release_names.json ("names") maps each v1.01
//     symbol to the release's;
//   - rac2-decomp symbol_addrs/{eu,usa-v2}/symbol_addrs.txt (CONFIRMED rows);
//   - openrac-mods difficulty-mod/src/rac2/discs.h and ammo-max/src/buy_all_rac2.cpp.
// Addresses below 0x1A7C80 (0x1A7D00 on PAL) are resident: the same in every level. Level-program
// data (the record table, the weapons-list mapping table) must be relocated each time it is used.
//
// This header is the only place the prototype keeps version-specific addresses.
#pragma once

#include <cstdint>
#include <string_view>

namespace orw::rac2 {

// The number of item ids the per-item arrays hold (0..55). The order list keeps ids in 6 bits.
inline constexpr int kItemCount = 56;
// Bytes in one row of the item record table (g_weaponTable).
inline constexpr std::uint32_t kRecordSize = 0xE0;
// Rows in the record table: 56 base rows (row == item id), then upgrade rows up to 118
// (launcher/core/src/save_edit_rac2.rs ITEMS chains). The save keeps 80 row bytes (chunk 30).
inline constexpr int kRecordRows = 120;

struct Disc {
    // openrac_api.version.
    const char* version;
    // One game tick in seconds (50 Hz PAL, 60 Hz NTSC-U).
    float tick_seconds;

    // ---- resident ----
    // The hero record (D_00189E20): +0x1220 the held moby, +0x1248 the item in hand (s32).
    std::uint32_t hero;
    // What the hero has in hand or on (D_001A7398, save chunk 32): s32[7] by equipment slot
    // (0 hand, 1 boots, 2 head, 3 pack).
    std::uint32_t equip_slots;
    // The quick select's 8 slots (D_001A73B8, save chunk 13): s32 item ids, 0 empty.
    std::uint32_t quick_select;
    // Each item's row in the record table (D_00139568 g_item_slot_to_record, chunk 30): u8.
    std::uint32_t record_row;
    // Ammo by item (D_00139688 g_item_ammo_counts, chunk 9): s32.
    std::uint32_t ammo;
    // Experience by item (D_00139868 g_weaponXp, chunk 40): s32, compared as value >> 5.
    std::uint32_t xp;
    // Weapon mod bits by item (D_001A7A80, chunk 42): u8.
    std::uint32_t mods;
    // An unnamed per-item byte array saved as chunk 45 (D_001A7AB8): u8.
    std::uint32_t chunk45;
    // Owned by item (D_001A7AF8 g_item_owned_flags, chunk 10): u8.
    std::uint32_t owned;
    // "New" mark by item (D_001A7B30, chunk 11): u8.
    std::uint32_t is_new;
    // The weapons list order (D_001A7B68, chunk 12): u8[32], low 6 bits id, 0x40 owned, 0xFF end.
    std::uint32_t order;

    // ---- level program (relocate_data each use) ----
    // The weapons-list mapping table (D_002403C0 g_help_mapping_table): {s32 id, s32 planet}
    // pairs, ended by id -2. level_validate_item_list drops ids that are not in it.
    std::uint32_t mapping_table;
};

inline constexpr std::uint32_t kHeroItemInHand = 0x1248;
inline constexpr std::uint32_t kHeroHeldMoby = 0x1220;

inline constexpr Disc kDiscs[] = {
    // USA v1.01
    {"ntsc", 1.0f / 60.0f,
     0x00189E20u, 0x001A7398u, 0x001A73B8u,
     0x00139568u, 0x00139688u, 0x00139868u,
     0x001A7A80u, 0x001A7AB8u, 0x001A7AF8u, 0x001A7B30u, 0x001A7B68u,
     0x002403C0u},
    // Europe v1.00
    {"pal", 1.0f / 50.0f,
     0x00189EA0u, 0x001A7418u, 0x001A7438u,
     0x001395E8u, 0x00139708u, 0x001398E8u,
     0x001A7B08u, 0x001A7B40u, 0x001A7B80u, 0x001A7BB8u, 0x001A7BF0u,
     0x002403C0u},
    // USA v2.00 (Greatest Hits)
    {"ntsc2", 1.0f / 60.0f,
     0x00189E20u, 0x001A7398u, 0x001A73B8u,
     0x00139568u, 0x00139688u, 0x00139868u,
     0x001A7A88u, 0x001A7AC0u, 0x001A7B00u, 0x001A7B38u, 0x001A7B70u,
     0x00240340u},
};

// The disc of openrac_api.version, or null for one the prototype does not know.
inline const Disc* find_disc(std::string_view version) {
    for (const Disc& d : kDiscs) {
        if (version == d.version) return &d;
    }
    return nullptr;
}

// Item record fields the prototype reads (all releases; port/game/rac2/README.md: same layout).
namespace record {
inline constexpr std::uint32_t kExists = 0x00;      // s32, non-zero for a real item
inline constexpr std::uint32_t kVersion = 0x04;     // u8, 0..3 (V1..V4)
inline constexpr std::uint32_t kEquipSlot = 0x0C;   // s32, equipment slot (0 hand, 1 boots, ...)
inline constexpr std::uint32_t kClass = 0x14;       // held moby class
inline constexpr std::uint32_t kIcon = 0x3C;        // HUD icon id (0 or 0xEA7E: none)
inline constexpr std::uint32_t kText = 0x42;        // s16 text id
inline constexpr std::uint32_t kName = 0x48;       // s16 name text id (the wheel's, decomp weapon_wheel_draw)
inline constexpr std::uint32_t kNext = 0x4A;        // s16 next version row
inline constexpr std::uint32_t kPrev = 0x4C;        // s16 previous version row
inline constexpr std::uint32_t kShotSpeed = 0x50;   // f32
inline constexpr std::uint32_t kShotsPerSec = 0x54; // f32
inline constexpr std::uint32_t kXpStep = 0x6C;      // s32, compared with xp >> 5
inline constexpr std::uint32_t kDamage = 0x70;      // f32
inline constexpr std::uint32_t kPrice = 0x80;       // s32 bolts
inline constexpr std::uint32_t kAmmoPrice = 0x88;   // u16
inline constexpr std::uint32_t kAmmoMax = 0x8E;     // u16
inline constexpr std::uint32_t kAmmoStart = 0x92;   // u16, ammo given with the item
}  // namespace record

}  // namespace orw::rac2
