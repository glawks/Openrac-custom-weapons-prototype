// Custom weapons in the vendor's own list (docs/19, 0.26.0). NTSC-U v1.01.
// SPDX-License-Identifier: MIT
//
// From the 0.25.0 hook probe: the vendor's state (relocated 0x21F240) holds 64 entries of 0x18
// bytes at +0x140 {item, kind (1 ammo), class (the preview model), price text (3291), marked,
// upgrade}, the count at +0x740 and the cursor at +0x80. Vendor_BuildList fills them (as the vendor
// opens and after each purchase), Vendor_Price gives the cursor entry's price, the name and the
// description come from Text_ById (the row's name id and its description id), and Vendor_DrawList
// asks Item_VersionColor once per icon, for the entries cursor-5 .. cursor+6 that exist, in order.
//
// So each custom weapon for sale is added as an entry of item 33 (the proxy) with its look's class.
// While an entry of ours is under the cursor its price, name and description are ours (the text
// through the port's text slots, 0x7F10 on). While the list is drawn, row 33's icon is set to each
// of our entries' own as its colour is asked, and put back after. The game's purchase gives item 33
// through Item_Give, which is caught: the framework grants the weapon instead.
#pragma once
#include <openrac/mod.hpp>

#include "core/registry.hpp"
#include "backend/rac2/proxy_backend.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>

namespace vendor_native {

constexpr int kProxy = orw::rac2::ProxyBackend::kProxyId;
constexpr std::int32_t kTextSlot = 0x7F10;

struct Vendor {
    using TextById = std::int32_t (*)(std::int32_t);
    std::function<void(const std::string&)> log;
    std::array<orw::Handle, 64> entry{};  // our weapon at each entry, 0 for the game's
    bool drawing = false;
    int draw_index = 0;       // the next entry whose colour is asked
    int draw_first = 0;
    bool icon_changed = false;
    std::uint32_t icon_saved = 0;
    char name_open = 0, name_close = 0;  // the colour codes around a description's name
    TextById text_fn = nullptr;
    bool text_tried = false;

    static bool valid(std::uint32_t a) { return a >= 0x100000 && a < 0x1FFFF00; }
    static std::uint32_t state(openrac::Mod& mod) { return mod.relocate(0x0021F240u); }
    static bool open(openrac::Mod& mod) {
        const std::uint32_t mode = mod.relocate(0x001A8BB0u);
        return valid(mode) && mod.memory().read<std::int32_t>(mode) == 5;
    }

    // Ours under the cursor, else 0.
    orw::Handle at_cursor(openrac::Mod& mod) const {
        const std::uint32_t v = state(mod);
        if (!valid(v) || !open(mod)) return orw::kNoWeapon;
        const int c = mod.memory().read<std::int32_t>(v + 0x80);
        if (c < 0 || c >= 64) return orw::kNoWeapon;
        if (mod.memory().read<std::int32_t>(v + 0x140u + 0x18u * static_cast<std::uint32_t>(c)) != kProxy) return orw::kNoWeapon;
        return entry[c];
    }

    // After the game's Vendor_BuildList: add each custom weapon for sale.
    void build(openrac::Mod& mod, const orw::Registry& registry, const orw::rac2::ProxyBackend& backend) {
        entry.fill(orw::kNoWeapon);
        const auto mem = mod.memory();
        const std::uint32_t v = state(mod);
        if (!valid(v)) return;
        int n = mem.read<std::int32_t>(v + 0x740);
        if (n < 0 || n > 64) return;
        const std::int32_t price_text = n > 0 ? mem.read<std::int32_t>(v + 0x140 + 12) : 3291;
        std::string added;
        for (orw::Handle h = 1; h <= registry.size() && n < 64; ++h) {
            if (registry.state(h)->owned || registry.def(h)->price <= 0) continue;
            const std::uint32_t e = v + 0x140u + 0x18u * static_cast<std::uint32_t>(n);
            mem.write<std::int32_t>(e, kProxy);
            mem.write<std::int32_t>(e + 4, 0);
            mem.write<std::int32_t>(e + 8, backend.look_class(registry, h));
            mem.write<std::int32_t>(e + 12, price_text);
            mem.write<std::int32_t>(e + 16, 0);
            mem.write<std::int32_t>(e + 20, 0);
            entry[n] = h;
            added += (added.empty() ? "" : ", ") + registry.def(h)->id + " at " + std::to_string(n);
            ++n;
        }
        mem.write<std::int32_t>(v + 0x740, n);
        if (!added.empty()) log("vendor: added " + added);
    }

    // Vendor_Price: ours under the cursor costs its price.
    bool price(openrac::Mod& mod, const orw::Registry& registry, std::int32_t* out) const {
        const orw::Handle h = at_cursor(mod);
        if (h == orw::kNoWeapon) return false;
        *out = registry.def(h)->price;
        return true;
    }

    // A text of our own, in a port text slot: its game address.
    std::int32_t slot_text(openrac::Mod& mod, int slot, const std::string& text) {
        if (!text_tried) {
            text_tried = true;
            text_fn = mod.function<TextById>("func_00288FB8");
            log(text_fn ? "vendor: text slots found" : "vendor: text slots not found (stock names stay)");
        }
        if (!text_fn) return 0;
        const std::int32_t at = text_fn(kTextSlot + slot);
        if (at == 0) return 0;
        const auto mem = mod.memory();
        const std::size_t len = std::min<std::size_t>(text.size(), 95);
        for (std::size_t i = 0; i < len; ++i) mem.write<char>(static_cast<std::uint32_t>(at) + static_cast<std::uint32_t>(i), text[i]);
        mem.write<char>(static_cast<std::uint32_t>(at) + static_cast<std::uint32_t>(len), 0);
        return at;
    }

    // Text_ById, after the original (`got` is its answer): ours for row 33's name and description
    // while our entry is under the cursor. Returns the address to give the game.
    std::int32_t text(openrac::Mod& mod, const orw::Registry& registry, const orw::rac2::ProxyBackend& backend,
                      std::int32_t id, std::int32_t got) {
        // Learn the colour codes the game puts around a description's name ("\x??Name\x??: ...").
        if (name_open == 0 && got != 0) {
            const auto mem = mod.memory();
            const char c0 = mem.read<char>(static_cast<std::uint32_t>(got));
            if (c0 != 0 && (c0 < 32 || c0 > 126)) {
                for (std::uint32_t i = 1; i < 60; ++i) {
                    const char c = mem.read<char>(static_cast<std::uint32_t>(got) + i);
                    if (c == 0) break;
                    if ((c < 32 || c > 126) && mem.read<char>(static_cast<std::uint32_t>(got) + i + 1) == ':') {
                        name_open = c0;
                        name_close = c;
                        break;
                    }
                }
            }
        }
        if (id >= kTextSlot && id < kTextSlot + 8) return got;
        const orw::Handle h = at_cursor(mod);
        if (h == orw::kNoWeapon) return got;
        const std::uint32_t names = backend.proxy_row_u32(0x48 & ~3u);
        const std::uint32_t texts = backend.proxy_row_u32(0x44);
        const auto name_id = static_cast<std::int16_t>(names & 0xFFFF);  // +0x48
        const auto text_id = static_cast<std::int16_t>(texts >> 16);     // +0x46 (decomp PreviewInfo.text)
        const orw::WeaponDef* d = registry.def(h);
        if (id == name_id) return slot_text(mod, 0, d->name);
        if (id == text_id) {
            std::string t = name_open ? std::string(1, name_open) + d->name + std::string(1, name_close) : d->name;
            return slot_text(mod, 1, t + ": " + d->description);
        }
        return got;
    }

    // Vendor_DrawList around the original. 0.26.1: DrawVendorItemSelectList reads an entry's icon
    // (GetIconFrame of its row's +0x3C) BEFORE it asks its colour, so row 33's icon is set for the
    // first entry here and, at each colour call, for the entry drawn next (0.26.0 set it for the
    // entry just asked, one too late: every custom entry showed the bound weapon's icon).
    void draw_begin(openrac::Mod& mod, const orw::Registry& registry, orw::rac2::ProxyBackend& backend) {
        const std::uint32_t v = state(mod);
        drawing = valid(v);
        if (!drawing) return;
        const int c = mod.memory().read<std::int32_t>(v + 0x80);
        draw_first = c > 5 ? c - 5 : 0;
        draw_index = draw_first;
        icon_changed = false;
        show_icon_of(mod, registry, backend, draw_first);
    }
    void draw_end(orw::rac2::ProxyBackend& backend) {
        if (icon_changed) backend.set_proxy_row_u32(0x3C, icon_saved);
        icon_changed = false;
        drawing = false;
    }
    // Row 33's icon for entry i: its weapon's when it is ours, else the row's own.
    void show_icon_of(openrac::Mod& mod, const orw::Registry& registry, orw::rac2::ProxyBackend& backend, int i) {
        if (i < 0 || i >= 64) return;
        const std::uint32_t v = state(mod);
        const bool ours = mod.memory().read<std::int32_t>(v + 0x140u + 0x18u * static_cast<std::uint32_t>(i)) == kProxy &&
                          entry[i] != orw::kNoWeapon;
        if (!ours) {
            if (icon_changed) backend.set_proxy_row_u32(0x3C, icon_saved);
            return;
        }
        if (!icon_changed) {
            icon_saved = backend.proxy_row_u32(0x3C);
            icon_changed = true;
        }
        // The icon is the u16 at +0x3C (the word's low half); +0x3E is kept.
        backend.set_proxy_row_u32(0x3C, (icon_saved & 0xFFFF0000u) | (backend.icon_of(registry, entry[i]) & 0xFFFFu));
    }
    // Item_VersionColor during the draw: entry draw_index has been read; set up the next one.
    void colour_asked(openrac::Mod& mod, const orw::Registry& registry, orw::rac2::ProxyBackend& backend) {
        if (!drawing) return;
        ++draw_index;
        show_icon_of(mod, registry, backend, draw_index);
    }

    // Item_Give(33) while ours is under the cursor: the purchase. Returns true when handled.
    bool give(openrac::Mod& mod, orw::Registry& registry, std::int32_t id) {
        if (id != kProxy) return false;
        const orw::Handle h = at_cursor(mod);
        if (h == orw::kNoWeapon) return false;
        log("vendor: bought " + registry.def(h)->id + ": " + orw::to_string(registry.grant(h)));
        return true;
    }
};

}  // namespace vendor_native
