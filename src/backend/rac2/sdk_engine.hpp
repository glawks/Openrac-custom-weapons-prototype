// The real Engine: RaC2 game memory and Item_Equip through the OpenRAC SDK.
#pragma once

#include "backend/rac2/discs.hpp"
#include "backend/rac2/engine.hpp"

#include "openrac/games/rac2.hpp"
#include "openrac/mod.hpp"

#include <cstdint>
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

    // The hero is class 0; his hand is the held piece worn in equipment slot 0 (hero_held names
    // its attach point).
    bool prop_attach_hand(int prop, const float offset[16]) override {
        int hero = -1;
        for (const openrac_moby& m : m_mod.moby_list()) {
            if (m.oclass == 0) {
                hero = m.slot;
                break;
            }
        }
        openrac_held held{};
        held.size = sizeof held;
        if (hero < 0 || !m_mod.hero_held(held)) return false;
        for (int i = 0; i < held.count && i < OPENRAC_HELD_MAX; ++i) {
            if (held.pieces[i].slot == 0) {
                return m_mod.prop_attach(prop, hero, held.pieces[i].joint, OPENRAC_ATTACH_HELD, offset);
            }
        }
        return false;
    }

    void prop_hide(int prop, bool hidden) override { m_mod.prop_hide(prop, hidden); }

    bool hide_held(bool hidden) override {
        if (hidden) {
            const std::uint32_t moby = held_moby();
            const int slot = moby != 0 ? m_mod.moby_slot_of(moby) : -1;
            if (slot < 0 || !m_mod.moby_hide(slot, true)) return false;
            m_hidden_moby = moby;
            m_hidden_slot = slot;
            return true;
        }
        // Shown again only if that slot still holds the moby that was hidden.
        if (m_hidden_slot >= 0 && m_mod.moby_slot_of(m_hidden_moby) == m_hidden_slot) {
            m_mod.moby_hide(m_hidden_slot, false);
        }
        m_hidden_slot = -1;
        m_hidden_moby = 0;
        return true;
    }

    void log(const std::string& line) override { m_mod.info(m_prefix + line); }

private:
    static constexpr std::uint32_t kRamSize = 0x2000000;  // the EE's 32 MB
    static constexpr std::uint32_t kMobyClass = 0xAA;     // s16 o_class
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
    std::uint32_t m_hidden_moby = 0;
    int m_hidden_slot = -1;
    std::string m_prefix;
};

}  // namespace orw::rac2
