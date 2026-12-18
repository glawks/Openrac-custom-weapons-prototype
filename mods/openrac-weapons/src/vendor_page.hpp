// Vendor step 3: a page of custom weapons at the game's vendor (docs/19). NTSC-U v1.01.
// SPDX-License-Identifier: MIT
//
// The vendor (game state 0x1A8BB0 == 5, its state at relocated 0x21F240) shows a carousel of
// entries along the bottom, the selected one's model in the middle, its name under it and its
// description at the top. Every custom weapon is item 33, so they are not put in its list: R2
// (unused there, vendor probe) shows a page of our own drawn with the overlay over the vendor's
// panels, and L2 or leaving goes back. While the page is shown, Left/Right move our cursor and
// Cross buys, and the game gets neither. Cross on a weapon not owned buys it at its price; on an
// owned one it fills its ammo at its ammo_price. The vendor's own sounds are used (Vendor-Buy-All:
// func_002E5CF8(sound, 17, owner +0x28): 7 bought, 2 refused).
#pragma once
#include <openrac/mod.hpp>

#include "core/registry.hpp"
#include "backend/rac2/proxy_backend.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace vendor_page {

constexpr std::uint16_t kL2 = 0x0100, kR2 = 0x0200, kRight = 0x0020, kLeft = 0x0080, kCross = 0x4000;

struct Item {
    int image = 0;  // overlay picture of its icon, 0 none
    std::string name, description;
    int price = 0, ammo = 0, max_ammo = 0, ammo_price = 0;
    bool owned = false;
};

struct Snapshot {
    bool vendor = false;  // a vendor is open, with no purchase dialog
    bool any = false;     // there is something to show on the page
    bool shown = false;
    int cursor = 0;
    int bolts = 0;
    std::vector<Item> items;
};

struct Page {
    using Sound = int (*)(int, int, std::uint32_t);
    std::function<void(const std::string&)> log;
    std::function<int(std::uint32_t)> image_for;  // icon key -> overlay picture (menu_pages')
    std::mutex lock;
    Snapshot snap;
    bool shown = false;
    int cursor = 0;
    std::vector<orw::Handle> list;
    std::uint16_t last = 0xFFFF, pressed = 0;
    Sound sound = nullptr;
    bool sound_tried = false;

    static bool valid(std::uint32_t a) { return a >= 0x100000 && a < 0x1FFFF00; }

    // The vendor's state when it is open with no purchase dialog, else 0.
    static std::uint32_t vendor(openrac::Mod& mod) {
        const auto mem = mod.memory();
        const std::uint32_t mode = mod.relocate(0x001A8BB0u), v = mod.relocate(0x0021F240u);
        if (!valid(mode) || !valid(v) || mem.read<std::int32_t>(mode) != 5) return 0;
        if (mem.read<std::int32_t>(v + 0x84) != 0) return 0;
        const int n = mem.read<std::int32_t>(v + 0x740);
        return n >= 1 && n <= 64 ? v : 0;
    }

    // Pad callback: note presses; while the page is shown keep Left, Right and Cross from the game.
    std::uint16_t pad(openrac::Mod& mod, std::uint16_t buttons) {
        const std::uint16_t down = static_cast<std::uint16_t>(~buttons);
        pressed |= static_cast<std::uint16_t>(down & last);
        last = buttons;
        if (!shown || vendor(mod) == 0) return buttons;
        return static_cast<std::uint16_t>(buttons | kLeft | kRight | kCross);
    }

    void play(openrac::Mod& mod, std::uint32_t v, int which) {
        if (!sound_tried) {
            sound_tried = true;
            sound = mod.function<Sound>("func_002E5CF8");
            log(sound ? "vendor sound found" : "vendor sound not found: no sound");
        }
        const std::uint32_t owner = mod.memory().read<std::uint32_t>(v + 0x28);
        if (sound && valid(owner)) sound(which, 17, owner);
    }

    static bool listed(const orw::Registry& r, orw::Handle h) {
        const orw::WeaponDef* d = r.def(h);
        if (r.state(h)->owned) return d->ammo_price > 0 && r.max_ammo(h) > 0;  // its ammo
        return d->price > 0;
    }

    void tick(openrac::Mod& mod, orw::Registry& registry, orw::rac2::ProxyBackend& backend) {
        const std::uint16_t p = pressed;
        pressed = 0;
        const std::uint32_t v = vendor(mod);
        std::vector<orw::Handle> now;
        if (v != 0)
            for (orw::Handle h = 1; h <= registry.size(); ++h)
                if (listed(registry, h)) now.push_back(h);
        if (v == 0 || now.empty()) {
            if (shown) log("vendor page closed");
            shown = false;
        } else if (!shown && (p & kR2)) {
            shown = true;
            if (cursor >= static_cast<int>(now.size())) cursor = 0;
            log("vendor page shown: " + std::to_string(now.size()) + " weapons");
        } else if (shown && (p & kL2)) {
            shown = false;
            log("vendor page: back to the vendor's own");
        }
        // Keep the cursor on the same weapon when the list changes (a buy lists its ammo).
        if (shown && !list.empty() && cursor < static_cast<int>(list.size())) {
            const auto at = std::find(now.begin(), now.end(), list[cursor]);
            if (at != now.end()) cursor = static_cast<int>(at - now.begin());
        }
        list = now;
        if (cursor >= static_cast<int>(list.size())) cursor = std::max(0, static_cast<int>(list.size()) - 1);
        const int bolts = v != 0 && mod.has_world() ? mod.bolts(0) : 0;
        if (shown) {
            const int n = static_cast<int>(list.size());
            if (p & kRight) cursor = (cursor + 1) % n;
            if (p & kLeft) cursor = (cursor + n - 1) % n;
            if (p & kCross) buy(mod, registry, v, list[cursor], bolts);
        }
        Snapshot s;
        s.vendor = v != 0;
        s.any = !list.empty();
        s.shown = shown;
        s.cursor = cursor;
        s.bolts = v != 0 && mod.has_world() ? mod.bolts(0) : 0;
        if (shown)
            for (orw::Handle h : list) {
                Item it;
                const orw::WeaponDef* d = registry.def(h);
                it.image = std::max(0, image_for(backend.icon_of(registry, h)));
                it.name = d->name;
                it.description = d->description;
                it.price = d->price;
                it.owned = registry.state(h)->owned;
                it.ammo = registry.state(h)->ammo;
                it.max_ammo = registry.max_ammo(h);
                it.ammo_price = d->ammo_price;
                s.items.push_back(it);
            }
        std::lock_guard<std::mutex> g(lock);
        snap = std::move(s);
    }

    void buy(openrac::Mod& mod, orw::Registry& registry, std::uint32_t v, orw::Handle h, int bolts) {
        const orw::WeaponDef* d = registry.def(h);
        if (!registry.state(h)->owned) {
            if (d->price <= 0 || bolts < d->price) {
                play(mod, v, 2);
                log("vendor page: " + d->id + " costs " + std::to_string(d->price) + ", " + std::to_string(bolts) + " bolts");
                return;
            }
            mod.bolts(-d->price);
            const orw::Result r = registry.grant(h);
            play(mod, v, 7);
            log("vendor page: bought " + d->id + " for " + std::to_string(d->price) + " bolts: " + orw::to_string(r));
            return;
        }
        std::int32_t rounds = 0, cost = 0;
        const orw::Result r = registry.buy_ammo(h, bolts, &rounds, &cost);
        if (cost > 0) mod.bolts(-cost);
        play(mod, v, rounds > 0 ? 7 : 2);
        log("vendor page: " + std::to_string(rounds) + " rounds for " + d->id + " (" + std::to_string(cost) + " bolts): " +
            orw::to_string(r));
    }

    // Text cut to fit `width` units, with "..." when cut.
    static std::string fit(const openrac_overlay* o, float h, std::string t, float width) {
        if (o->text_width(o->context, h, t.c_str()) <= width) return t;
        while (!t.empty() && o->text_width(o->context, h, (t + "...").c_str()) > width) t.pop_back();
        return t + "...";
    }
    static void centred(const openrac_overlay* o, float cx, float cy, float h, std::uint32_t rgba, const std::string& t) {
        const float w = o->text_width(o->context, h, t.c_str());
        o->text(o->context, cx - w / 2.0f + 1.0f, cy - h / 2.0f + 1.0f, h, 0x000000C0u, t.c_str());
        o->text(o->context, cx - w / 2.0f, cy - h / 2.0f, h, rgba, t.c_str());
    }

    // The overlay. Places are from the 18 Dec vendor screenshot (2560x1440: 5 px a unit across,
    // 3.214 down), in 512x448 units.
    void draw(const openrac_overlay* o) {
        Snapshot s;
        {
            std::lock_guard<std::mutex> g(lock);
            s = snap;
        }
        if (o == nullptr || !s.vendor || !s.any) return;
        const char* hint = s.shown ? "L2  < Vendor" : "Custom weapons >  R2";
        const float th = 11.0f, tw = o->text_width(o->context, th, hint);
        o->rect(o->context, 256.0f - tw / 2.0f - 6.0f, 18.0f, tw + 12.0f, th + 6.0f, 0x101820C0u);
        o->text(o->context, 256.0f - tw / 2.0f, 21.0f, th, 0xFFFFFFFFu, hint);
        if (!s.shown || s.items.empty()) return;
        const bool images = openrac::overlay_has_images(o);
        constexpr std::uint32_t kPanel = 0x082638FFu;  // the vendor's dark panel blue
        const Item& it = s.items[std::min<std::size_t>(s.cursor, s.items.size() - 1)];
        // Description bar (top).
        o->rect(o->context, 122.0f, 67.0f, 268.0f, 22.0f, kPanel);
        centred(o, 256.0f, 78.0f, 13.0f, 0xC8E6F5FFu, fit(o, 13.0f, it.name + ": " + it.description, 260.0f));
        // Middle panel: the icon large in place of the 3D model, and the cost line.
        o->rect(o->context, 178.0f, 120.0f, 160.0f, 126.0f, kPanel);
        if (images && it.image > 0) o->image(o->context, it.image, 258.0f, 172.0f, 72.0f, 72.0f, 0.0f, 0xFFFFFFFFu);
        char line[64];
        std::uint32_t colour = 0xFFFFFFFFu;
        if (!it.owned) {
            std::snprintf(line, sizeof line, "Cost: %d", it.price);
            if (s.bolts < it.price) colour = 0xFF3030FFu;  // red when it cannot be paid, as the game's
        } else if (it.ammo >= it.max_ammo) {
            std::snprintf(line, sizeof line, "Ammo full: %d/%d", it.ammo, it.max_ammo);
        } else {
            const int fill = (it.max_ammo - it.ammo) * it.ammo_price;
            std::snprintf(line, sizeof line, "Ammo %d/%d  Fill: %d", it.ammo, it.max_ammo, fill);
            if (s.bolts < it.ammo_price) colour = 0xFF3030FFu;
        }
        centred(o, 258.0f, 234.0f, 14.0f, colour, line);
        // Name panel.
        o->rect(o->context, 140.0f, 285.0f, 232.0f, 36.0f, kPanel);
        centred(o, 256.6f, 303.0f, 16.0f, 0xFFFFFFFFu, it.owned ? it.name + " Ammo" : it.name);
        // Carousel: the selected one in the middle, as the game's.
        o->rect(o->context, 92.0f, 350.0f, 330.0f, 62.0f, kPanel);
        for (int k = -3; k <= 3; ++k) {
            const int n = static_cast<int>(s.items.size());
            if (n < 2 && k != 0) continue;
            const int i = s.cursor + k;
            if (i < 0 || i >= n) continue;
            const float cx = 256.6f + 41.0f * static_cast<float>(k);
            if (images && s.items[i].image > 0)
                o->image(o->context, s.items[i].image, cx, 377.0f, 34.0f, 34.0f, 0.0f, k == 0 ? 0xFFFFFFFFu : 0xFFFFFF90u);
        }
        // The selection box (the game's is a thin yellow square).
        const float bx = 236.0f, by = 351.0f, bw = 41.6f, bh = 59.0f, t = 1.0f;
        constexpr std::uint32_t kBox = 0xC8C070FFu;
        o->rect(o->context, bx, by, bw, t, kBox);
        o->rect(o->context, bx, by + bh - t, bw, t, kBox);
        o->rect(o->context, bx, by, t, bh, kBox);
        o->rect(o->context, bx + bw - t, by, t, bh, kBox);
    }
};

}  // namespace vendor_page
