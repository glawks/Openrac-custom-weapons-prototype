// The real Engine: RaC2 game memory and Item_Equip through the OpenRAC SDK.
#pragma once

#include "backend/rac2/discs.hpp"
#include "backend/rac2/engine.hpp"

#include "openrac/games/rac2.hpp"
#include "openrac/mod.hpp"

#include <cstdint>
#include <cstdio>
#include <string>

namespace orw::rac2 {

class SdkEngine final : public Engine {
public:
    // `prefix` starts every log line ("[orw] ").
    SdkEngine(openrac::Mod& mod, const Disc& disc, std::string prefix)
        : m_mod(mod), m_disc(disc), m_prefix(std::move(prefix)) {}

    int level() const override { return m_mod.loaded_level(); }

    int hand() const override { return mem().read<std::int32_t>(m_disc.hero + kHeroItemInHand); }

    int held_class() const override {
        const std::uint32_t moby = mem().read<std::uint32_t>(m_disc.hero + kHeroHeldMoby);
        if (moby == 0 || moby >= kRamSize - 0x100) return -1;
        return mem().read<std::int16_t>(moby + kMobyClass);
    }

    bool row_ready(int id) const override { return m_mod.weapon_record(id) != 0; }

    std::uint32_t table_u32(int row, std::uint32_t offset) const override {
        const openrac::gaddr at = table_row(row);
        return at == 0 ? 0 : mem().read<std::uint32_t>(at + offset);
    }
    std::uint16_t table_u16(int row, std::uint32_t offset) const override {
        const openrac::gaddr at = table_row(row);
        return at == 0 ? 0 : mem().read<std::uint16_t>(at + offset);
    }

    void copy_table_row(int row, int to) override {
        const openrac::gaddr src = table_row(row);
        const openrac::gaddr dst = m_mod.weapon_record(to);
        if (src == 0 || dst == 0 || src == dst) return;
        for (std::uint32_t off = 0; off < kRecordSize; off += 4) {
            mem().write<std::uint32_t>(dst + off, mem().read<std::uint32_t>(src + off));
        }
    }

    std::uint32_t row_u32(int id, std::uint32_t offset) const override {
        const openrac::gaddr rec = m_mod.weapon_record(id);
        return rec == 0 ? 0 : mem().read<std::uint32_t>(rec + offset);
    }

    void set_row_u32(int id, std::uint32_t offset, std::uint32_t value) override {
        const openrac::gaddr rec = m_mod.weapon_record(id);
        if (rec != 0) mem().write<std::uint32_t>(rec + offset, value);
    }

    void set_row_u16(int id, std::uint32_t offset, std::uint16_t value) override {
        const openrac::gaddr rec = m_mod.weapon_record(id);
        if (rec != 0) mem().write<std::uint16_t>(rec + offset, value);
    }

    int quick_slot(int slot) const override {
        return mem().read<std::int32_t>(m_disc.quick_select + 4 * u(slot));
    }
    void set_quick_slot(int slot, int id) override {
        mem().write<std::int32_t>(m_disc.quick_select + 4 * u(slot), id);
    }
    // kWheelClosedSelection (EQS, USA v1.01 only so far): the slot the wheel closed on.
    int wheel_close_stamp() const override {
        if (!(m_disc.ui.features & kUiWheel)) return -1;
        const openrac::gaddr at = m_mod.relocate(m_disc.ui.wheel_close);
        return at == 0 ? -1 : mem().read<std::int32_t>(at);
    }
    int wheel_selection() const override {
        if (!(m_disc.ui.features & kUiWheel)) return -1;
        // A level program global: ask where it is now (0.10.1 read the unrelocated address, which
        // never changed).
        const openrac::gaddr at = m_mod.relocate(m_disc.ui.wheel_selection);
        return at == 0 ? -1 : mem().read<std::int32_t>(at);
    }
    int last_held() const override {
        if (!(m_disc.ui.features & kUiWheel)) return -1;
        return mem().read<std::int32_t>(m_disc.ui.last_held);
    }
    // EQS's live_cache (glawks/expanded-quick-select src/rac2.cpp): the page list's first page,
    // only while the wheel is set up with 8 slots on page 0. Entries 0x1C bytes: icon u32 at +0,
    // item s32 at +0x18. NTSC-U v1.01 addresses; level program globals, so relocated.
    openrac::gaddr quick_cache() const {
        if (!(m_disc.ui.features & kUiWheel)) return 0;
        const openrac::gaddr count = m_mod.relocate(m_disc.ui.wheel_count);
        const openrac::gaddr index = m_mod.relocate(m_disc.ui.wheel_page);
        const openrac::gaddr pages = m_mod.relocate(m_disc.ui.wheel_pages);
        if (!valid(count) || !valid(index) || !valid(pages)) return 0;
        if (mem().read<std::int32_t>(count) != 8 || mem().read<std::int32_t>(index) != 0) return 0;
        const openrac::gaddr list = mem().read<std::uint32_t>(pages);
        if (!valid(list) || list % 4 != 0) return 0;
        const openrac::gaddr cache = mem().read<std::uint32_t>(list);
        return valid(cache) && cache % 4 == 0 ? cache : 0;
    }
    bool quick_icon(int slot, int* item, std::uint32_t* icon) const override {
        const openrac::gaddr cache = quick_cache();
        if (cache == 0 || slot < 0 || slot >= kQuickSlots) return false;
        *icon = mem().read<std::uint32_t>(cache + 0x1C * u(slot));
        *item = mem().read<std::int32_t>(cache + 0x1C * u(slot) + 0x18);
        return true;
    }
    void set_quick_icon(int slot, std::uint32_t icon) override {
        const openrac::gaddr cache = quick_cache();
        if (cache != 0 && slot >= 0 && slot < kQuickSlots) mem().write<std::uint32_t>(cache + 0x1C * u(slot), icon);
    }
    bool set_quick_entry(int slot, int item, std::uint32_t icon) override {
        const openrac::gaddr cache = quick_cache();
        if (cache == 0 || slot < 0 || slot >= kQuickSlots) return false;
        const openrac::gaddr at = cache + 0x1C * u(slot);
        mem().write<std::uint32_t>(at, icon);
        mem().write<std::int32_t>(at + 4, 0);
        mem().write<std::int32_t>(at + 0x18, item);
        return true;
    }
    void set_last_held(int id) override {
        if (m_disc.ui.features & kUiWheel) mem().write<std::int32_t>(m_disc.ui.last_held, id);
    }
    int equip_slot(int slot) const override {
        return mem().read<std::int32_t>(m_disc.equip_slots + 4 * u(slot));
    }
    void set_equip_slot(int slot, int id) override {
        mem().write<std::int32_t>(m_disc.equip_slots + 4 * u(slot), id);
    }

    bool owned(int id) const override { return mem().read<std::uint8_t>(m_disc.owned + u(id)) != 0; }
    void set_owned(int id, bool owned) override {
        mem().write<std::uint8_t>(m_disc.owned + u(id), owned ? 1 : 0);
    }
    std::int32_t ammo(int id) const override { return mem().read<std::int32_t>(m_disc.ammo + 4 * u(id)); }
    void set_ammo(int id, std::int32_t ammo) override { mem().write<std::int32_t>(m_disc.ammo + 4 * u(id), ammo); }
    std::int32_t xp(int id) const override { return mem().read<std::int32_t>(m_disc.xp + 4 * u(id)); }
    void set_xp(int id, std::int32_t xp) override { mem().write<std::int32_t>(m_disc.xp + 4 * u(id), xp); }

    // Calls what the mod's own Item_Equip hook goes on to (the game's function, or a mod loaded
    // earlier), so the equip goes through the same path as the game's callers.
    int equip(int id) override {
        const auto original = m_mod.original<openrac::rac2::Item_Equip>();
        return original != nullptr ? original(id) : -1;
    }

    // ---- props ----

    std::uint32_t loads() const override { return m_mod.play_status().loads; }

    std::uint32_t held_moby() const override {
        const std::uint32_t moby = mem().read<std::uint32_t>(m_disc.hero + kHeroHeldMoby);
        return (moby == 0 || moby >= kRamSize - 0x100) ? 0 : moby;
    }

    int prop_create(const std::string& path) override { return m_mod.prop_create(path); }

    bool prop_frame(int prop, float out[16]) const override { return m_mod.prop_frame(prop, out); }
    bool prop_animate(int prop, int clip, float seconds, bool loop) override {
        return m_mod.prop_animate(prop, clip, seconds, loop);
    }

    // The hero's moby (figure_slot(-1)); his hand is the held piece worn in equipment slot 0, whose
    // attach point hero_held names. If the port refuses that, the hero's grip joint (56) is tried
    // without the attach-point flag. Each try is logged the first time it is refused (0.5.1:
    // 0.5.0's attach was refused on NTSC-U with no reason given).
    bool prop_attach_hand(int prop, const float offset[16]) override {
        int hero = m_mod.figure_slot(-1);
        if (hero < 0) {
            for (const openrac_moby& m : m_mod.moby_list()) {
                if (m.oclass == 0) {
                    hero = m.slot;
                    break;
                }
            }
        }
        openrac_held held{};
        held.size = sizeof held;
        const bool have_held = m_mod.hero_held(held);
        int joint = -1;
        for (int i = 0; have_held && i < held.count && i < OPENRAC_HELD_MAX; ++i) {
            if (held.pieces[i].slot == 0) {
                joint = held.pieces[i].joint;
                break;
            }
        }
        if (hero >= 0 && joint >= 0 && m_mod.prop_attach(prop, hero, joint, OPENRAC_ATTACH_HELD, offset)) {
            return true;
        }
        const bool grip = hero >= 0 && m_mod.prop_attach(prop, hero, kHeroGripJoint, 0, offset);
        if (!m_attach_logged) {
            m_attach_logged = true;
            std::string pieces;
            for (int i = 0; have_held && i < held.count && i < OPENRAC_HELD_MAX; ++i) {
                pieces += " [slot " + std::to_string(held.pieces[i].slot) + " item " + std::to_string(held.pieces[i].item) +
                          " class " + std::to_string(held.pieces[i].oclass) + " joint " + std::to_string(held.pieces[i].joint) + "]";
            }
            log("prop attach: hero slot " + std::to_string(hero) + ", has_prop_attach " +
                std::to_string(m_mod.has_prop_attach()) + ", hero_held " + std::to_string(have_held) + pieces +
                "; attach point " + std::to_string(joint) + " refused" + (grip ? ", grip joint 56 taken" : ", grip joint 56 refused too"));
        }
        return grip;
    }

    void prop_hide(int prop, bool hidden) override { m_mod.prop_hide(prop, hidden); }

    // Hides the held moby two ways: moby_hide on its slot, and a render-only replacement with no
    // class (moby_visuals, class -1), which is what RACRL's mod relies on. 0.5.1 used moby_hide
    // alone and the Lancer stayed drawn under the prop on NTSC-U.
    bool hide_held(bool hidden) override {
        if (hidden) {
            const std::uint32_t moby = held_moby();
            const int slot = moby != 0 ? m_mod.moby_slot_of(moby) : -1;
            const bool use_hide = m_hide_mode == 0 || m_hide_mode == 2;
            const bool use_visual = m_hide_mode == 0 || m_hide_mode == 1;
            const bool by_slot = use_hide && slot >= 0 && m_mod.moby_hide(slot, true);
            const openrac_moby_visual none{moby, -1, 0.0f};
            const bool by_visual = use_visual && moby != 0 && m_mod.moby_visuals(&none, 1);
            if (!m_hide_logged) {
                m_hide_logged = true;
                char line[200];
                std::snprintf(line, sizeof line, "hide held moby 0x%08X (hide mode %d): slot %d (moby_hide %s), moby_visuals %s",
                              moby, m_hide_mode, slot, use_hide ? (by_slot ? "ok" : "refused") : "off",
                              use_visual ? (by_visual ? "ok" : "refused") : "off");
                log(line);
            }
            m_hidden_moby = moby;
            m_hidden_slot = by_slot ? slot : -1;
            m_hidden_visual = by_visual;
            return by_slot || by_visual || m_hide_mode == 3;
        }
        // Shown again only if that slot still holds the moby that was hidden.
        if (m_hidden_slot >= 0 && m_mod.moby_slot_of(m_hidden_moby) == m_hidden_slot) {
            m_mod.moby_hide(m_hidden_slot, false);
        }
        if (m_hidden_visual) m_mod.moby_visuals(nullptr, 0);
        m_hidden_slot = -1;
        m_hidden_moby = 0;
        m_hidden_visual = false;
        return true;
    }

    int death_record_item(std::uint32_t moby, int* attacker_class) const override {
        if (attacker_class) *attacker_class = -1;
        if (!valid(moby)) return -1;
        if (!(mem().read<std::uint16_t>(moby + 0x34) & 0x20)) return -1;
        const std::uint32_t pvars = mem().read<std::uint32_t>(moby + 0x68);
        if (!valid(pvars)) return -1;
        const std::uint32_t rec = mem().read<std::uint32_t>(pvars);
        if (!valid(rec)) return -1;
        const std::uint32_t attacker = mem().read<std::uint32_t>(rec + 0x18);
        if (attacker_class && valid(attacker)) *attacker_class = mem().read<std::int16_t>(attacker + kMobyClass);
        return mem().read<std::uint8_t>(rec + 0x17);
    }

    // How the held moby is hidden while a model is in the hand (setting "hide_mode"):
    // 0 both moby_hide and moby_visuals, 1 moby_visuals only, 2 moby_hide only, 3 not at all.
    void set_hide_mode(int mode) {
        if (mode == m_hide_mode) return;
        if (m_hidden_moby != 0) hide_held(false);
        m_hide_mode = mode;
        m_hide_logged = false;
    }

    void log(const std::string& line) override { m_mod.info(m_prefix + line); }

private:
    static constexpr std::uint32_t kRamSize = 0x2000000;  // the EE's 32 MB
    static constexpr std::uint32_t kMobyClass = 0xAA;     // s16 o_class
    static bool valid(std::uint32_t a) { return a >= 0x100000 && a < kRamSize - 0x100; }
    static std::uint32_t u(int id) { return static_cast<std::uint32_t>(id); }
    openrac::Memory mem() const { return m_mod.memory(); }

    // Row `row`'s address: the table's start is the wrench's row less its row index times the
    // row size (the port gives rows by item only). 0 when the level program is not loaded.
    openrac::gaddr table_row(int row) const {
        if (row < 0 || row >= kRecordRows) return 0;
        const openrac::gaddr wrench = m_mod.weapon_record(kWrench);
        if (wrench == 0) return 0;
        const std::uint32_t at = mem().read<std::uint8_t>(m_disc.record_row + kWrench);
        return wrench - at * kRecordSize + static_cast<std::uint32_t>(row) * kRecordSize;
    }
    static constexpr int kWrench = 10;

    openrac::Mod& m_mod;
    const Disc& m_disc;
    static constexpr int kHeroGripJoint = 56;  // the hero's grip joint (RACRL's notes)
    bool m_attach_logged = false;
    bool m_hide_logged = false;
    bool m_hidden_visual = false;
    int m_hide_mode = 0;
    std::uint32_t m_hidden_moby = 0;
    int m_hidden_slot = -1;
    std::string m_prefix;
};

}  // namespace orw::rac2
