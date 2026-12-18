// Phase 5 step 5a: a read-only probe of the pause menu's item grid (docs/18).
// SPDX-License-Identifier: MIT
//
// Logs, never writes: which pause screen is open (Weapons or the Quick Select editor), the 24 cells
// of the item grid (10 bytes each, item id at +6), the cursor fields and the quick select slots,
// when a screen opens, when a cell changes, and on each press of a face or shoulder button there.
// Addresses: NTSC-U v1.01, as RACRL's grid.h and EQS's rac2.cpp found them (facts only, no code).
#pragma once
#include <openrac/mod.hpp>

#include <array>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>

namespace menu_probe {

struct State {
    int view = -1;                       // 0 none, 1 Weapons, 2 Quick Select editor
    std::array<std::uint8_t, 240> cells{};
    std::uint16_t last_buttons = 0xFFFF;  // active low, as the pad report has them
    std::uint16_t pressed = 0;            // new presses since the last tick
    std::uint32_t cursor_sum = 0;
};

inline State& state() {
    static State s;
    return s;
}

inline bool valid(std::uint32_t a) { return a >= 0x100000 && a < 0x1FFFF00; }

inline std::string hex(std::uint32_t v) {
    char b[16];
    std::snprintf(b, sizeof b, "%x", v);
    return b;
}

// Pad callback: remember new presses (the tick logs them).
inline void pad(std::uint16_t buttons) {
    State& s = state();
    const std::uint16_t down = static_cast<std::uint16_t>(~buttons);
    s.pressed |= static_cast<std::uint16_t>(down & s.last_buttons);
    s.last_buttons = buttons;
}

inline std::string names(std::uint16_t p) {
    static const char* n[16] = {"select", "L3", "R3", "start", "up", "right", "down", "left",
                                "L2", "R2", "L1", "R1", "triangle", "circle", "cross", "square"};
    std::string out;
    for (int i = 0; i < 16; ++i)
        if (p & (1u << i)) out += (out.empty() ? "" : "+") + std::string(n[i]);
    return out;
}

inline void tick(openrac::Mod& mod, const std::function<void(const std::string&)>& log) {
    State& s = state();
    const auto mem = mod.memory();
    const std::uint32_t mode_at = mod.relocate(0x001A8BB0u), pause = mod.relocate(0x001F2840u);
    const std::uint32_t arena_at = mod.relocate(0x001A8CFCu);
    if (!valid(mode_at) || !valid(pause) || !valid(arena_at)) return;
    const int mode = mem.read<std::int32_t>(mode_at);
    const std::uint32_t arena = mem.read<std::uint32_t>(arena_at);
    const std::uint32_t page = mode == 3 && mem.read<std::int32_t>(pause + 4) > 0 ? mem.read<std::uint32_t>(pause + 20) : 0;
    int view = 0;
    if (page != 0 && valid(arena)) {
        if (page == mod.relocate(0x00259D40u)) view = 1;
        else if (page == mod.relocate(0x0025A058u)) view = 2;
    }
    const std::uint16_t pressed = s.pressed;
    s.pressed = 0;
    if (view != s.view) {
        log("[probe] screen " + std::to_string(s.view) + " -> " + std::to_string(view) + " (mode " +
            std::to_string(mode) + ", page " + hex(page) + ")");
        s.view = view;
        s.cells.fill(0);
        s.cursor_sum = 0;
    }
    if (view == 0) return;
    const std::uint32_t grid = mod.relocate(0x00259F58u);
    const std::uint32_t inv = arena + 0x39590u, ed = arena + 0x3A388u;
    if (!valid(grid)) return;
    // The cells: logged whole when any byte changes.
    std::array<std::uint8_t, 240> now{};
    for (std::uint32_t i = 0; i < now.size(); ++i) now[i] = mem.read<std::uint8_t>(grid + i);
    if (now != s.cells) {
        s.cells = now;
        std::string line = "[probe] grid at " + hex(grid) + ":";
        for (int j = 0; j < 24; ++j) {
            line += " [";
            for (int k = 0; k < 10; ++k) {
                char b[4];
                std::snprintf(b, sizeof b, "%02x", now[10 * j + k]);
                line += b;
            }
            line += "]";
        }
        log(line);
        log("[probe] grid +240..+260: " + hex(mem.read<std::uint32_t>(grid + 240)) + " " +
            hex(mem.read<std::uint32_t>(grid + 244)) + " " + hex(mem.read<std::uint16_t>(grid + 246)));
    }
    // The cursors: logged when they move or a button goes down.
    const std::int32_t c[8] = {mem.read<std::int32_t>(inv + 0x4FC), mem.read<std::int32_t>(inv + 0x500),
                               mem.read<std::int32_t>(ed + 0x7CC),  mem.read<std::int32_t>(ed + 0x814),
                               mem.read<std::int32_t>(ed + 0x818),  mem.read<std::int32_t>(ed + 0x81C),
                               mem.read<std::int32_t>(ed + 0x820),  mem.read<std::int32_t>(mod.relocate(0x0018B068u))};
    std::uint32_t sum = 0;
    for (const auto v : c) sum = sum * 31u + static_cast<std::uint32_t>(v);
    if (sum == s.cursor_sum && pressed == 0) return;
    s.cursor_sum = sum;
    std::string slots;
    for (int i = 0; i < 8; ++i) slots += (i ? "," : "") + std::to_string(mem.read<std::int32_t>(0x001A73B8u + 4u * i));
    log("[probe] " + std::string(view == 1 ? "weapons" : "editor") + (pressed ? " press " + names(pressed) : " cursor") +
        ": inv x,y " + std::to_string(c[0]) + "," + std::to_string(c[1]) + "; ed ring " + std::to_string(c[2]) +
        " grid " + std::to_string(c[3]) + "," + std::to_string(c[4]) + " focus " + std::to_string(c[5]) + " item " +
        std::to_string(c[6]) + "; equipped " + std::to_string(c[7]) + "; quick " + slots);
}

}  // namespace menu_probe
