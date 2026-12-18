// Vendor step 1: a read-only probe of the vendor screen (docs/19). Nothing is written.
// SPDX-License-Identifier: MIT
//
// Known from the user's Vendor-Buy-All (NTSC-U v1.01): game state 0x1A8BB0 is 5 at a vendor; the
// vendor's state is relocated 0x21F240: +0x80 cursor, +0x84 purchase dialog (0 none), +0x140 the
// entries (0x18 bytes: item s32 +0, kind s32 +4), +0x740 their count (at most 64). This logs those
// when the vendor opens and whenever they change, which words of the state's first 0x140 bytes
// change (to find a tab or page field and the panel), and every button pressed there.
#pragma once
#include <openrac/mod.hpp>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>

namespace vendor_probe {

struct Probe {
    std::function<void(const std::string&)> log;
    bool enabled = true;
    bool open = false;
    std::uint16_t last = 0xFFFF, pressed = 0;
    int cursor = -1, dialog = -1, count = -1;
    std::array<std::uint32_t, 0x50> head{};  // the state's first 0x140 bytes, as words
    int diff_lines = 0;

    static bool valid(std::uint32_t a) { return a >= 0x100000 && a < 0x1FFFF00; }

    void pad(std::uint16_t buttons) {
        const std::uint16_t down = static_cast<std::uint16_t>(~buttons);
        pressed |= static_cast<std::uint16_t>(down & last);
        last = buttons;
    }

    void dump_entries(const openrac::Mod& mod, std::uint32_t v, int n) {
        const auto mem = mod.memory();
        for (int i = 0; i < n && i < 64; ++i) {
            const std::uint32_t e = v + 0x140u + 0x18u * static_cast<std::uint32_t>(i);
            char b[160];
            std::snprintf(b, sizeof b, "vendor entry %2d: item %d kind %d | %08x %08x %08x %08x", i,
                          mem.read<std::int32_t>(e), mem.read<std::int32_t>(e + 4), mem.read<std::uint32_t>(e + 8),
                          mem.read<std::uint32_t>(e + 12), mem.read<std::uint32_t>(e + 16), mem.read<std::uint32_t>(e + 20));
            log(b);
        }
    }

    void tick(openrac::Mod& mod) {
        const std::uint16_t p = pressed;
        pressed = 0;
        if (!enabled) return;
        const auto mem = mod.memory();
        const std::uint32_t mode = mod.relocate(0x001A8BB0u), v = mod.relocate(0x0021F240u);
        const bool now = valid(mode) && valid(v) && mem.read<std::int32_t>(mode) == 5;
        if (!now) {
            if (open) log("vendor probe: vendor closed");
            open = false;
            return;
        }
        const int c = mem.read<std::int32_t>(v + 0x80), d = mem.read<std::int32_t>(v + 0x84), n = mem.read<std::int32_t>(v + 0x740);
        std::array<std::uint32_t, 0x50> h{};
        for (std::uint32_t i = 0; i < h.size(); ++i) h[i] = mem.read<std::uint32_t>(v + 4 * i);
        char b[200];
        if (!open) {
            open = true;
            diff_lines = 0;
            std::snprintf(b, sizeof b, "vendor probe: open, state at %x, cursor %d dialog %d count %d, owner +0x28 %08x", v, c, d, n,
                          mem.read<std::uint32_t>(v + 0x28));
            log(b);
            for (std::uint32_t i = 0; i < h.size(); i += 8) {
                std::string line = "vendor +" + std::to_string(4 * i) + ":";
                for (std::uint32_t k = i; k < i + 8; ++k) {
                    char w[12];
                    std::snprintf(w, sizeof w, " %08x", h[k]);
                    line += w;
                }
                log(line);
            }
            dump_entries(mod, v, n);
        } else {
            if (c != cursor || d != dialog || n != count) {
                const std::uint32_t e = v + 0x140u + 0x18u * static_cast<std::uint32_t>(c >= 0 && c < 64 ? c : 0);
                std::snprintf(b, sizeof b, "vendor probe: cursor %d dialog %d count %d (entry: item %d kind %d)", c, d, n,
                              mem.read<std::int32_t>(e), mem.read<std::int32_t>(e + 4));
                log(b);
                if (n != count) dump_entries(mod, v, n);
            }
            // Which head words change (at most 300 lines a visit; floats shown too).
            for (std::uint32_t i = 0; i < h.size() && diff_lines < 300; ++i) {
                if (h[i] == head[i] || i == 0x80 / 4 || i == 0x84 / 4) continue;
                float f;
                std::memcpy(&f, &h[i], 4);
                std::snprintf(b, sizeof b, "vendor +0x%x: %08x -> %08x (%g)", 4 * i, head[i], h[i], static_cast<double>(f));
                log(b);
                ++diff_lines;
            }
        }
        if (p) {
            std::snprintf(b, sizeof b, "vendor probe: pressed %04x (L2 0100 R2 0200 L1 0400 R1 0800 X 4000 Sq 8000)", p);
            log(b);
        }
        cursor = c;
        dialog = d;
        count = n;
        head = h;
    }
};

}  // namespace vendor_probe
