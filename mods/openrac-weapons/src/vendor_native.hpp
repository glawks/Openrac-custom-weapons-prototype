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
//
// 0.27.0, ammo (docs/19 step 2): each owned custom weapon with an ammo price gets a kind 1 entry of
// item 33 after the game's last ammo entry. The game's ammo dialog reads the price per round
// (+0x88 u16) and the cap (+0x8E u16) from row 33 and the rounds held from ammo[33], so while such an
// entry is under the cursor those are that weapon's (the backend's ammo sync paused). After a
// purchase the game rebuilds the list; the rise in ammo[33] is then credited to the weapon. Leaving
// the entry or the vendor puts row 33 and ammo[33] back.
#pragma once
#include <openrac/mod.hpp>

#include "core/registry.hpp"
#include "backend/rac2/proxy_backend.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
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
    std::uint32_t version_saved = 0;  // row 33's word at +0x04 (the version byte, the icon's colour)
    char name_open = 0, name_close = 0;  // the colour codes around a description's name
    TextById text_fn = nullptr;
    bool text_tried = false;

    static bool valid(std::uint32_t a) { return a >= 0x100000 && a < 0x1FFFF00; }
    static std::uint32_t state(openrac::Mod& mod) { return mod.relocate(0x0021F240u); }
    static bool open(openrac::Mod& mod) {
        const std::uint32_t mode = mod.relocate(0x001A8BB0u);
        return valid(mode) && mod.memory().read<std::int32_t>(mode) == 5;
    }

    // Ours under the cursor, else 0; `kind` (0 the weapon, 1 its ammo) when given.
    orw::Handle at_cursor(openrac::Mod& mod, std::int32_t* kind = nullptr) const {
        const std::uint32_t v = state(mod);
        if (!valid(v) || !open(mod)) return orw::kNoWeapon;
        const int c = mod.memory().read<std::int32_t>(v + 0x80);
        if (c < 0 || c >= 64 || c >= mod.memory().read<std::int32_t>(v + 0x740)) return orw::kNoWeapon;
        const std::uint32_t e = v + 0x140u + 0x18u * static_cast<std::uint32_t>(c);
        if (mod.memory().read<std::int32_t>(e) != kProxy) return orw::kNoWeapon;
        if (kind) *kind = mod.memory().read<std::int32_t>(e + 4);
        return entry[c];
    }
    // Ours under the cursor when it is a weapon (kind 0) entry.
    orw::Handle weapon_at_cursor(openrac::Mod& mod) const {
        std::int32_t kind = -1;
        const orw::Handle h = at_cursor(mod, &kind);
        return kind == 0 ? h : orw::kNoWeapon;
    }

    // ---- 0.27.0: ammo ----
    orw::Handle shown = orw::kNoWeapon;  // the weapon whose ammo row 33 shows now
    std::uint32_t saved_88 = 0, saved_8c = 0;
    std::int32_t saved_ammo = 0, shown_ammo = 0;

    static bool sells_ammo(const orw::Registry& registry, orw::Handle h) {
        return registry.state(h)->owned && registry.def(h)->ammo_price > 0 && registry.max_ammo(h) > 0;
    }
    void show_ammo(orw::Registry& registry, orw::rac2::ProxyBackend& backend, orw::Handle h) {
        saved_88 = backend.proxy_row_u32(0x88);
        saved_8c = backend.proxy_row_u32(0x8C);
        saved_ammo = backend.proxy_ammo();
        backend.pause_ammo_sync(true);
        const auto price = static_cast<std::uint32_t>(std::clamp<std::int32_t>(registry.def(h)->ammo_price, 1, 0xFFFF));
        const auto cap = static_cast<std::uint32_t>(std::clamp<std::int32_t>(registry.max_ammo(h), 1, 0xFFFF));
        backend.set_proxy_row_u32(0x88, (saved_88 & 0xFFFF0000u) | price);  // +0x88 price per round
        backend.set_proxy_row_u32(0x8C, (saved_8c & 0x0000FFFFu) | (cap << 16));  // +0x8E cap
        shown_ammo = registry.state(h)->ammo;
        backend.set_proxy_ammo(shown_ammo);
        shown = h;
    }
    void hide_ammo(orw::rac2::ProxyBackend& backend) {
        if (shown == orw::kNoWeapon) return;
        backend.set_proxy_row_u32(0x88, saved_88);
        backend.set_proxy_row_u32(0x8C, saved_8c);
        backend.set_proxy_ammo(saved_ammo);
        backend.pause_ammo_sync(false);  // the next sync writes the bound weapon's cap and ammo
        shown = orw::kNoWeapon;
    }
    // Rounds the game added to ammo[33] since it was shown go to the weapon.
    void credit_ammo(orw::Registry& registry, orw::rac2::ProxyBackend& backend) {
        if (shown == orw::kNoWeapon) return;
        const std::int32_t now = backend.proxy_ammo();
        if (now == shown_ammo) return;
        const auto r = registry.set_ammo(shown, now);
        log("vendor: ammo for " + registry.def(shown)->id + ": " + std::to_string(shown_ammo) + " -> " +
            std::to_string(now) + " (" + orw::to_string(r) + ")");
        shown_ammo = now;
    }
    // ---- 0.28.0: the weapon's own model in the preview ----
    int preview_class = -1;       // the class whose menu pictures we draw with our model, -1 none
    orw::Handle preview_for = orw::kNoWeapon;
    float preview_tune = 1.0f;    // setting vendor_model_scale
    // 0.30.0: the middle of a stock class's own mesh (its .glb as the port draws it), in model
    // space; false when not found. Set by main.cpp.
    std::function<bool(int cls, float out[3])> native_centre;
    float preview_turn[3] = {0.0f, 0.0f, 0.0f};  // 0.28.1: settings vendor_model_turn_x/y/z (degrees)
    // 0.29.0: the point the vendor holds still while it spins the preview (see pivot()).
    float applied_tune[7] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    // The point (in the preview moby's model space) that the vendor keeps still while the model
    // spins. Each frame the vendor's preview update (level code L00_00374C18) turns the moby about
    // its own z, rebuilds its matrix (func_002A0F48, which also puts the world centre of the class's
    // bounding sphere for the current animation frame at moby +0x00, in 1/1024 units), then moves
    // the moby by (position - that centre) and rebuilds it: the sphere's centre stays on the pivot.
    // Our mesh only replaces what is drawn, so that sphere is still the borrowed class's: in model
    // space its centre is sphere.xyz / 1024 (func_002A0F48 scales it by the moby's scale, as the
    // vertices are). False until the vendor has bound its preview moby.
    static bool pivot(openrac::Mod& mod, float out[3]) {
        const auto mem = mod.memory();
        const std::uint32_t v = state(mod);
        if (!valid(v) || mem.read<std::int32_t>(v + 0x88) == 0) return false;  // modelActive
        const std::uint32_t moby = mem.read<std::uint32_t>(v + 0x2C);
        if (!valid(moby)) return false;
        const std::uint32_t cls = mem.read<std::uint32_t>(moby + 0x24);
        if (!valid(cls)) return false;
        const std::uint8_t frame = mem.read<std::uint8_t>(moby + 0x42);
        std::uint32_t sphere = moby + 0x80;  // the cached one (frame 255 is a blend the game keeps)
        if (frame != 255) {
            const std::uint32_t p = mem.read<std::uint32_t>(cls + 0x48 + 4u * frame);
            if (valid(p)) sphere = p;
        }
        for (int i = 0; i < 3; ++i) out[i] = mem.read<float>(sphere + 4u * static_cast<std::uint32_t>(i)) / 1024.0f;
        return true;
    }

    // 0.29.1: the preview's pose. BindVendorPreviewModel (L00_0037A2E8) takes the preview's place
    // (camera space), size (w) and first turn from g_preview_pose_table[entry item] (level data
    // L00_0028D900, 64 bytes an item: rotation, position, then the upgraded version's two, picked
    // by the item row's +0x04). Our entries are item 33, which has no pose of its own, so while one
    // is under the cursor row 33 holds the look's own pose (both halves the look's first), as a
    // stock entry of that weapon would get. Put back when the cursor leaves. (0.29.3: place and size
    // only, see below.)
    static constexpr std::uint32_t kPoseTable = 0x0028D900u;
    orw::Handle posed = orw::kNoWeapon;
    std::array<std::uint32_t, 16> pose_saved{};
    void pose(openrac::Mod& mod, const orw::Registry& registry, orw::Handle want) {
        if (want == posed) return;
        const auto mem = mod.memory();
        // A level-program global (D_L00_...): relocate_level, not relocate (0.29.1 read the wrong place).
        const std::uint32_t table = mod.relocate_level(0, kPoseTable);
        if (!valid(table)) return;
        const std::uint32_t row33 = table + 64u * static_cast<std::uint32_t>(kProxy);
        if (posed != orw::kNoWeapon)
            for (std::uint32_t i = 0; i < 16; ++i) mem.write<std::uint32_t>(row33 + 4 * i, pose_saved[i]);
        posed = want;
        if (want == orw::kNoWeapon) return;
        for (std::uint32_t i = 0; i < 16; ++i) pose_saved[i] = mem.read<std::uint32_t>(row33 + 4 * i);
        const int item = orw::rac2::ProxyBackend::look_item(registry.presentation(want));
        const std::uint32_t from = table + 64u * static_cast<std::uint32_t>(item);
        // 0.29.3: the look's place and size (+0x10, w = size) only. Its first turn (+0x00) is posed
        // for the look's own model (the Gravity Bomb's tilt turned our mesh at an odd angle); the
        // turn stays item 33's, which the weapon's own menu_model_rotation was tuned against.
        for (std::uint32_t half = 0; half < 2; ++half)
            for (std::uint32_t i = 4; i < 8; ++i) mem.write<std::uint32_t>(row33 + 32 * half + 4 * i, mem.read<std::uint32_t>(from + 4 * i));
        log("vendor: preview pose of item " + std::to_string(item) + " for " + registry.def(want)->id + " (place " +
            std::to_string(mem.read<float>(from + 16)) + " " + std::to_string(mem.read<float>(from + 20)) + " " +
            std::to_string(mem.read<float>(from + 24)) + ", size " + std::to_string(mem.read<float>(from + 28)) +
            "; item 33's own: place " + std::to_string(as_float(pose_saved[4])) + " " + std::to_string(as_float(pose_saved[5])) +
            " " + std::to_string(as_float(pose_saved[6])) + ", size " + std::to_string(as_float(pose_saved[7])) + ")");
    }
    static float as_float(std::uint32_t u) {
        float f;
        std::memcpy(&f, &u, 4);
        return f;
    }

    void preview(openrac::Mod& mod, const orw::Registry& registry, const orw::rac2::ProxyBackend& backend) {
        orw::Handle want = weapon_at_cursor(mod);
        pose(mod, registry, want);
        if (want != orw::kNoWeapon && registry.def(want)->menu_model.empty()) want = orw::kNoWeapon;
        float pv[3] = {0.0f, 0.0f, 0.0f};
        if (want != orw::kNoWeapon && !pivot(mod, pv)) return;  // the preview model is not bound yet
        // 0.30.0: the height, separately from the pivot. The game holds the borrowed class's sphere
        // centre still (x, y and z); a stock weapon's mesh is drawn about its own middle, which
        // need not be that centre. Ours keeps the pivot across (so it does not orbit) and takes
        // the stock mesh's middle for its height (model z, the spin axis, along which a shift
        // cannot make it orbit), so it sits as high as the stock model of its look would.
        float native[3] = {0.0f, 0.0f, 0.0f};
        bool have_native = false;
        if (want != orw::kNoWeapon && native_centre) {
            const int cls = backend.look_class(registry, want);
            have_native = cls > 0 && native_centre(cls, native);
            if (have_native) pv[2] = native[2];
        }
        const float tune[7] = {preview_tune, preview_turn[0], preview_turn[1], preview_turn[2], pv[0], pv[1], pv[2]};
        const bool retune = !std::equal(tune, tune + 7, applied_tune);
        if (want == preview_for && !(retune && want != orw::kNoWeapon)) return;
        std::copy(tune, tune + 7, applied_tune);
        if (preview_class >= 0) mod.moby_model_class(preview_class, OPENRAC_MODEL_MENU, -1);
        preview_class = -1;
        preview_for = want;
        if (want == orw::kNoWeapon) return;
        const orw::WeaponDef* d = registry.def(want);
        const int cls = backend.look_class(registry, want);
        const int model = mod.model_create(d->menu_model);
        if (cls <= 0 || model < 0) {
            log("vendor: no preview model for " + d->id + (model < 0 ? " (model_create refused " + d->menu_model + ")" : " (no class)"));
            return;
        }
        orw::WeaponDef m;
        m.model_scale = d->menu_model_scale * preview_tune;
        for (int i = 0; i < 3; ++i) {
            m.model_offset[i] = d->menu_model_offset[i] + pv[i];
            m.model_rotation[i] = d->menu_model_rotation[i] + preview_turn[i];
        }
        float matrix[16];
        orw::rac2::ProxyBackend::model_matrix(m, matrix);
        // 0.29.0: the mesh's middle (turned and scaled) goes on the class's bounding-sphere centre,
        // the point the vendor keeps still each frame, so it spins on the spot as a stock one does.
        const float* c = d->menu_model_centre;
        for (int r = 0; r < 3; ++r)
            matrix[12 + r] -= matrix[r] * c[0] + matrix[4 + r] * c[1] + matrix[8 + r] * c[2];
        const int r = mod.moby_model_class(cls, OPENRAC_MODEL_MENU, model, matrix);
        if (r == OPENRAC_HOOK_OK) preview_class = cls;
        log("vendor: preview of " + d->id + " drawn with " + d->menu_model + " on class " + std::to_string(cls) +
            " (place " + std::to_string(pv[0]) + " " + std::to_string(pv[1]) + " " + std::to_string(pv[2]) +
            (have_native ? ", stock mesh middle " + std::to_string(native[0]) + " " + std::to_string(native[1]) + " " +
                               std::to_string(native[2])
                         : std::string(", stock mesh not found (height = pivot)")) +
            ", centre " + std::to_string(d->menu_model_centre[0]) + " " + std::to_string(d->menu_model_centre[1]) + " " +
            std::to_string(d->menu_model_centre[2]) + ", scale " + std::to_string(m.model_scale) + ", turn " + std::to_string(m.model_rotation[0]) + " " +
            std::to_string(m.model_rotation[1]) + " " + std::to_string(m.model_rotation[2]) + ", offset " +
            std::to_string(m.model_offset[0]) + " " + std::to_string(m.model_offset[1]) + " " +
            std::to_string(m.model_offset[2]) + ")" +
            (r == OPENRAC_HOOK_OK ? "" : r == OPENRAC_HOOK_TAKEN ? ": taken by another mod" : ": refused"));
    }

    // Once a tick and before each draw: row 33 shows the ammo of the entry under the cursor.
    void update(openrac::Mod& mod, orw::Registry& registry, orw::rac2::ProxyBackend& backend) {
        preview(mod, registry, backend);
        std::int32_t kind = -1;
        orw::Handle want = at_cursor(mod, &kind);
        if (kind != 1 || (want != orw::kNoWeapon && !sells_ammo(registry, want))) want = orw::kNoWeapon;
        if (want == shown) return;
        credit_ammo(registry, backend);
        hide_ammo(backend);
        if (want != orw::kNoWeapon) show_ammo(registry, backend, want);
    }

    // After the game's Vendor_BuildList: add each custom weapon for sale.
    // Before the game's Vendor_BuildList (it runs after each purchase): credit bought rounds.
    void before_build(orw::Registry& registry, orw::rac2::ProxyBackend& backend) { credit_ammo(registry, backend); }

    void build(openrac::Mod& mod, const orw::Registry& registry, const orw::rac2::ProxyBackend& backend) {
        entry.fill(orw::kNoWeapon);
        const auto mem = mod.memory();
        const std::uint32_t v = state(mod);
        if (!valid(v)) return;
        int n = mem.read<std::int32_t>(v + 0x740);
        if (n < 0 || n > 64) return;
        const std::int32_t price_text = n > 0 ? mem.read<std::int32_t>(v + 0x140 + 12) : 3291;
        std::string added;
        // 0.27.0: ammo entries after the game's last ammo entry (the game's later ones move down).
        int at = 0;
        std::int32_t ammo_text = price_text;
        for (int i = 0; i < n; ++i) {
            const std::uint32_t e = v + 0x140u + 0x18u * static_cast<std::uint32_t>(i);
            if (mem.read<std::int32_t>(e + 4) == 1) {
                at = i + 1;
                ammo_text = mem.read<std::int32_t>(e + 12);
            }
        }
        for (orw::Handle h = 1; h <= registry.size() && n < 64; ++h) {
            if (!sells_ammo(registry, h)) continue;
            for (int i = n; i > at; --i) {  // move entries at..n-1 down one
                const std::uint32_t to = v + 0x140u + 0x18u * static_cast<std::uint32_t>(i);
                for (std::uint32_t w = 0; w < 0x18; w += 4) mem.write<std::int32_t>(to + w, mem.read<std::int32_t>(to - 0x18 + w));
                entry[i] = entry[i - 1];
            }
            const std::uint32_t e = v + 0x140u + 0x18u * static_cast<std::uint32_t>(at);
            mem.write<std::int32_t>(e, kProxy);
            mem.write<std::int32_t>(e + 4, 1);
            mem.write<std::int32_t>(e + 8, backend.look_class(registry, h));
            mem.write<std::int32_t>(e + 12, ammo_text);
            mem.write<std::int32_t>(e + 16, 0);
            mem.write<std::int32_t>(e + 20, 0);
            entry[at] = h;
            added += (added.empty() ? "" : ", ") + registry.def(h)->id + " ammo at " + std::to_string(at);
            ++at;
            ++n;
        }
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
        const orw::Handle h = weapon_at_cursor(mod);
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
        if (icon_changed) {
            backend.set_proxy_row_u32(0x3C, icon_saved);
            backend.set_proxy_row_u32(0x04, version_saved);
        }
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
            if (icon_changed) {
                backend.set_proxy_row_u32(0x3C, icon_saved);
                backend.set_proxy_row_u32(0x04, version_saved);
            }
            return;
        }
        if (!icon_changed) {
            icon_saved = backend.proxy_row_u32(0x3C);
            version_saved = backend.proxy_row_u32(0x04);
            icon_changed = true;
        }
        // 0.27.1: the colour too. The draw reads the version (+0x04) after the icon and before it
        // asks the colour, so it is set one ahead with the icon (0.27.0 left the bound weapon's on
        // every custom entry).
        const auto ver = static_cast<std::uint32_t>(backend.look_version(registry, entry[i]) & 0xFF);
        backend.set_proxy_row_u32(0x04, (version_saved & 0xFFFFFF00u) | ver);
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
        const orw::Handle h = weapon_at_cursor(mod);
        if (h == orw::kNoWeapon) return false;
        log("vendor: bought " + registry.def(h)->id + ": " + orw::to_string(registry.grant(h)));
        return true;
    }
};

}  // namespace vendor_native
