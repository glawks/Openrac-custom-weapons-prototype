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

    virtual void log(const std::string& line) = 0;
};

}  // namespace orw::rac2
