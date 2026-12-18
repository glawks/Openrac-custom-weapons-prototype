// Phase 5 step 5b: a page of custom weapons on the pause menu's Weapons screen (docs/18).
// SPDX-License-Identifier: MIT
//
// The Weapons screen draws a fixed grid of 24 cells (relocated 0x259F58 on NTSC-U v1.01; 10 bytes
// a cell: icon u32 at +0, item id u16 at +6; 4 columns by 6 rows). R2 there shows page 2: one cell
// per owned custom weapon, each item 33 with that weapon's own icon. L2, or leaving the screen,
// puts the stock cells back. Cross on a custom cell is kept from the game (it would equip 33 with
// whatever row is bound) and the weapon is put in hand once play resumes, through the framework.
// Facts from the 5a probe (18 Dec); the approach is RACRL's grid.h, written anew (no code copied).
#pragma once
#include <openrac/mod.hpp>

#include "core/registry.hpp"
#include "backend/rac2/proxy_backend.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace menu_pages {

constexpr std::uint16_t kL2 = 0x0100, kR2 = 0x0200, kCross = 0x4000;
constexpr int kCells = 24, kCellSize = 10, kColumns = 4;
// The stock grid's items, in order (probe, NTSC-U v1.01): the page is only swapped over this.
constexpr std::array<std::uint16_t, kCells> kStock = {30, 42, 22, 24, 23, 41, 26, 45, 31, 29, 37, 27,
                                                      28, 25, 32, 16, 18, 12, 53, 14, 17, 43, 44, 9};

struct Pages {
    std::function<void(const std::string&)> log;
    bool on = false;                     // page 2 is shown
    std::uint32_t grid = 0;              // where it was written
    std::array<std::uint8_t, kCells * kCellSize> stock{};
    std::array<orw::Handle, kCells> cell{};  // page 2: each cell's weapon
    std::uint16_t last = 0xFFFF;         // pad, active low
    std::uint16_t pressed = 0;
    orw::Handle pick = orw::kNoWeapon;   // chosen on page 2, put in hand when play resumes
    int last_cursor = -1;

    static bool valid(std::uint32_t a) { return a >= 0x100000 && a < 0x1FFFF00; }

    // The Weapons screen is open (mode 3, its pause page): the grid's address, else 0.
    static std::uint32_t weapons_grid(openrac::Mod& mod, std::uint32_t* inv) {
        const auto mem = mod.memory();
        const std::uint32_t mode = mod.relocate(0x001A8BB0u), pause = mod.relocate(0x001F2840u);
        const std::uint32_t arena_at = mod.relocate(0x001A8CFCu);
        if (!valid(mode) || !valid(pause) || !valid(arena_at)) return 0;
        if (mem.read<std::int32_t>(mode) != 3 || mem.read<std::int32_t>(pause + 4) <= 0) return 0;
        if (mem.read<std::uint32_t>(pause + 20) != mod.relocate(0x00259D40u)) return 0;
        const std::uint32_t arena = mem.read<std::uint32_t>(arena_at);
        const std::uint32_t grid = mod.relocate(0x00259F58u);
        if (!valid(arena) || !valid(grid)) return 0;
        *inv = arena + 0x39590u;
        return grid;
    }

    // Pad callback (before the game reads it): note presses, and keep Cross on a custom cell from
    // the game. Returns the buttons to give the game.
    std::uint16_t pad(openrac::Mod& mod, std::uint16_t buttons) {
        const std::uint16_t down = static_cast<std::uint16_t>(~buttons);
        pressed |= static_cast<std::uint16_t>(down & last);
        last = buttons;
        if (!on) return buttons;
        std::uint32_t inv = 0;
        if (weapons_grid(mod, &inv) != grid) return buttons;
        if (down & kCross) return static_cast<std::uint16_t>(buttons | kCross);
        return buttons;
    }

    void restore(openrac::Mod& mod, const char* why) {
        if (!on) return;
        on = false;
        if (valid(grid)) {
            const auto mem = mod.memory();
            for (int i = 0; i < kCells * kCellSize; ++i) mem.write<std::uint8_t>(grid + static_cast<std::uint32_t>(i), stock[i]);
        }
        log(std::string("weapons page 1 back (") + why + ")");
    }

    bool show(openrac::Mod& mod, const orw::Registry& registry, const orw::rac2::ProxyBackend& backend) {
        const auto mem = mod.memory();
        // Only over the stock grid as the probe saw it.
        for (int j = 0; j < kCells; ++j)
            if (mem.read<std::uint16_t>(grid + kCellSize * j + 6) != kStock[j]) {
                log("weapons page 2 refused: cell " + std::to_string(j) + " is not the stock grid's");
                return false;
            }
        std::vector<orw::Handle> list;
        for (orw::Handle h = 1; h <= registry.size(); ++h)
            if (registry.state(h)->owned && registry.state(h)->available) list.push_back(h);
        if (list.empty()) {
            log("weapons page 2: no custom weapons owned");
            return false;
        }
        for (int i = 0; i < kCells * kCellSize; ++i) stock[i] = mem.read<std::uint8_t>(grid + static_cast<std::uint32_t>(i));
        cell.fill(orw::kNoWeapon);
        std::string names;
        for (int j = 0; j < kCells; ++j) {
            const std::uint32_t at = grid + static_cast<std::uint32_t>(kCellSize * j);
            const orw::Handle h = j < static_cast<int>(list.size()) ? list[j] : orw::kNoWeapon;
            cell[j] = h;
            mem.write<std::uint32_t>(at, h ? backend.icon_of(registry, h) : 0u);
            mem.write<std::uint16_t>(at + 6, static_cast<std::uint16_t>(h ? orw::rac2::ProxyBackend::kProxyId : 0));
            if (h) names += (names.empty() ? "" : ", ") + registry.def(h)->id;
        }
        on = true;
        log("weapons page 2: " + names);
        return true;
    }

    // Each frame.
    void tick(openrac::Mod& mod, orw::Registry& registry, orw::rac2::ProxyBackend& backend) {
        const std::uint16_t p = pressed;
        pressed = 0;
        std::uint32_t inv = 0;
        const std::uint32_t g = weapons_grid(mod, &inv);
        if (g == 0) {
            restore(mod, "screen left");
            last_cursor = -1;
            // Play again: the weapon picked on page 2 goes in hand.
            if (pick != orw::kNoWeapon && mod.play_status().phase == OPENRAC_PLAY_PLAYING) {
                const orw::Handle h = pick;
                pick = orw::kNoWeapon;
                log("weapons page 2 pick: " + registry.def(h)->id + " " +
                    orw::to_string(backend.request_hand(registry, h)));
            }
            return;
        }
        const auto mem = mod.memory();
        const int x = mem.read<std::int32_t>(inv + 0x4FC), y = mem.read<std::int32_t>(inv + 0x500);
        const int index = x >= 0 && x < kColumns && y >= 0 ? x + kColumns * y : -1;
        if (!on && (p & kR2)) {
            grid = g;
            show(mod, registry, backend);
        } else if (on && (p & kL2)) {
            restore(mod, "L2");
        }
        if (!on || index < 0 || index >= kCells) return;
        const orw::Handle h = cell[index];
        if (index != last_cursor) {
            last_cursor = index;
            if (h) log("weapons page 2 cursor on " + registry.def(h)->id);
        }
        if ((p & kCross) && h) {
            pick = h;
            log("weapons page 2: " + registry.def(h)->id + " picked (in hand when play resumes)");
        }
    }
};

}  // namespace menu_pages
