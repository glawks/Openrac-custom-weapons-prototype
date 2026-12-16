// Borrowed-id probe (stage 1 of the custom weapon prototype, docs/01-borrowed-id-safety.md).
//
// A read-only diagnostic: it never writes game memory and every hook it takes calls the original
// unchanged. It answers the questions source analysis cannot, on the player's own discs:
//
//   1. What each candidate id's item record holds on every level of every release (the record
//      table is level data, not code, so no checked-in file has it).
//   2. Whether a candidate is in the weapons-list mapping table (level data too): an id in it is
//      put in the weapons list at each level start by gfx_run_filter_over_all_slots.
//   3. Whether anything in normal play gives, equips, spends ammo for or levels up a candidate id
//      (Item_Give, Item_Equip, Weapon_TakeAmmo, Weapon_LevelUp, Item_Upgrade), including callers
//      that take the id from level data (pickups, NPCs, crates).
//   4. Whether any per-item byte of a candidate (owned, new, record row, ammo, experience, mods,
//      chunk 45) changes, or a candidate appears in the hand, the equipment slots, the quick
//      select or the weapons list, without this mod doing anything.
//
// Play normally with it on (new game, a few planets, a vendor, a death, a save and a load), then
// send the log lines that start with "[probe]".
#include "openrac/mod.hpp"

#include "openrac/games/rac2.hpp"

#include "backend/rac2/discs.hpp"

#include <array>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

namespace r2 = orw::rac2;

// The twelve ids the investigation could not name (docs/01-borrowed-id-safety.md).
constexpr std::array<int, 12> kCandidates = {0, 1, 6, 11, 15, 33, 34, 35, 40, 47, 48, 52};
// Known ids dumped beside them, as a reference for what a real record looks like:
// 12 Bomb Glove (moby shot), 30 Lancer (stream), 42 Gravity Bomb, 10 the wrench.
constexpr std::array<int, 4> kReferences = {10, 12, 30, 42};

openrac::Mod* g_mod = nullptr;
const r2::Disc* g_disc = nullptr;
bool g_trace_all = false;
std::uint64_t g_tick = 0;
int g_last_level = -2;
int g_dump_wait = 0;

bool is_candidate(int id) {
    for (int c : kCandidates) {
        if (c == id) return true;
    }
    return false;
}

void logf(const char* fmt, ...) {
    char line[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(line, sizeof line, fmt, args);
    va_end(args);
    g_mod->info(std::string("[probe] ") + line);
}

// ---- 1 and 2: dumps at each level start ----

void dump_record(int id) {
    const openrac::gaddr rec = g_mod->weapon_record(id);
    if (rec == 0) {
        logf("level %d item %d: no record address", g_mod->loaded_level(), id);
        return;
    }
    const auto m = g_mod->memory();
    const int row = m.read<std::uint8_t>(g_disc->record_row + static_cast<std::uint32_t>(id));
    logf("level %d item %d row %d @0x%08X exists=%d version=%u slot=%d class=%d icon=0x%04X "
         "text=0x%04X next=%d prev=%d speed=%g rate=%g step=%d damage=%g price=%d ammo_price=%u "
         "ammo_max=%u ammo_start=%u",
         g_mod->loaded_level(), id, row, rec,
         m.read<std::int32_t>(rec + r2::record::kExists),
         m.read<std::uint8_t>(rec + r2::record::kVersion),
         m.read<std::int32_t>(rec + r2::record::kEquipSlot),
         m.read<std::int32_t>(rec + r2::record::kClass),
         m.read<std::uint16_t>(rec + r2::record::kIcon),
         static_cast<std::uint16_t>(m.read<std::int16_t>(rec + r2::record::kText)),
         m.read<std::int16_t>(rec + r2::record::kNext),
         m.read<std::int16_t>(rec + r2::record::kPrev),
         m.read<float>(rec + r2::record::kShotSpeed),
         m.read<float>(rec + r2::record::kShotsPerSec),
         m.read<std::int32_t>(rec + r2::record::kXpStep),
         m.read<float>(rec + r2::record::kDamage),
         m.read<std::int32_t>(rec + r2::record::kPrice),
         m.read<std::uint16_t>(rec + r2::record::kAmmoPrice),
         m.read<std::uint16_t>(rec + r2::record::kAmmoMax),
         m.read<std::uint16_t>(rec + r2::record::kAmmoStart));
    // The whole row, 32 bytes a line, for anything the fields above miss.
    for (std::uint32_t off = 0; off < r2::kRecordSize; off += 32) {
        char hex[32 * 2 + 1];
        for (std::uint32_t i = 0; i < 32; ++i) {
            std::snprintf(hex + i * 2, 3, "%02X", m.read<std::uint8_t>(rec + off + i));
        }
        logf("level %d item %d +0x%02X %s", g_mod->loaded_level(), id, off, hex);
    }
}

void dump_mapping_table() {
    const openrac::gaddr table = g_mod->relocate(g_disc->mapping_table);
    const auto m = g_mod->memory();
    std::string ids;
    std::string hits;
    int n = 0;
    for (; n < 128; ++n) {
        const std::int32_t id = m.read<std::int32_t>(table + 8u * n);
        const std::int32_t planet = m.read<std::int32_t>(table + 8u * n + 4);
        if (id == -2) break;
        ids += std::to_string(id) + ":" + std::to_string(planet) + " ";
        if (is_candidate(id)) hits += std::to_string(id) + " ";
    }
    logf("level %d mapping table @0x%08X (%d entries, %s): %s", g_mod->loaded_level(), table, n,
         n == 128 ? "NO END MARKER, address may be wrong" : "ended by -2", ids.c_str());
    logf("level %d mapping table candidates: %s", g_mod->loaded_level(),
         hits.empty() ? "none" : hits.c_str());
}

// Any row of the table whose version links (+0x4A next, +0x4C previous) lead to a candidate's
// base row: such a row would be another item's upgrade, not a spare. Rows are counted from the
// table's start, which weapon_record(0) gives (row 0 is item 0's).
void check_links() {
    const openrac::gaddr table = g_mod->weapon_record(0) -
        static_cast<openrac::gaddr>(g_mod->memory().read<std::uint8_t>(g_disc->record_row)) * r2::kRecordSize;
    const auto m = g_mod->memory();
    std::string hits;
    for (int row = 0; row < r2::kRecordRows; ++row) {
        const openrac::gaddr rec = table + static_cast<openrac::gaddr>(row) * r2::kRecordSize;
        const int next = m.read<std::int16_t>(rec + r2::record::kNext);
        const int prev = m.read<std::int16_t>(rec + r2::record::kPrev);
        for (int c : kCandidates) {
            if (c == 0 || row == c) continue;
            if (next == c || prev == c) {
                hits += "row" + std::to_string(row) + (next == c ? "->" : "<-") + std::to_string(c) + " ";
            }
        }
    }
    logf("level %d links into candidate rows: %s", g_mod->loaded_level(), hits.empty() ? "none" : hits.c_str());
}

void dump_level() {
    logf("level %d dump (disc %s)", g_mod->loaded_level(), g_disc->version);
    for (int id : kCandidates) dump_record(id);
    for (int id : kReferences) dump_record(id);
    dump_mapping_table();
    check_links();
}

// ---- 4: candidate bytes, watched every tick ----

struct Snapshot {
    std::uint8_t owned, is_new, row, mods, chunk45;
    std::int32_t ammo, xp;
    bool operator!=(const Snapshot& o) const { return std::memcmp(this, &o, sizeof *this) != 0; }
};

std::array<Snapshot, r2::kItemCount> g_last{};
bool g_have_last = false;
int g_last_hand = -1;
std::string g_last_places;

Snapshot read_snapshot(int id) {
    const auto m = g_mod->memory();
    const auto u = static_cast<std::uint32_t>(id);
    Snapshot s{};
    s.owned = m.read<std::uint8_t>(g_disc->owned + u);
    s.is_new = m.read<std::uint8_t>(g_disc->is_new + u);
    s.row = m.read<std::uint8_t>(g_disc->record_row + u);
    s.mods = m.read<std::uint8_t>(g_disc->mods + u);
    s.chunk45 = m.read<std::uint8_t>(g_disc->chunk45 + u);
    s.ammo = m.read<std::int32_t>(g_disc->ammo + 4 * u);
    s.xp = m.read<std::int32_t>(g_disc->xp + 4 * u);
    return s;
}

// Where candidate ids appear in the hand, equipment slots, quick select and weapons list.
std::string candidate_places() {
    const auto m = g_mod->memory();
    std::string out;
    for (int slot = 0; slot < 7; ++slot) {
        const std::int32_t id = m.read<std::int32_t>(g_disc->equip_slots + 4u * slot);
        if (id != 0 && is_candidate(id)) out += "equip[" + std::to_string(slot) + "]=" + std::to_string(id) + " ";
    }
    for (int slot = 0; slot < 8; ++slot) {
        const std::int32_t id = m.read<std::int32_t>(g_disc->quick_select + 4u * slot);
        if (id != 0 && is_candidate(id)) out += "quick[" + std::to_string(slot) + "]=" + std::to_string(id) + " ";
    }
    for (int i = 0; i < 32; ++i) {
        const std::uint8_t raw = m.read<std::uint8_t>(g_disc->order + static_cast<std::uint32_t>(i));
        if (raw == 0xFF) continue;
        if (is_candidate(raw & 0x3F) && (raw & 0x3F) != 0) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "order[%d]=0x%02X ", i, raw);
            out += buf;
        }
    }
    return out;
}

void watch() {
    const auto m = g_mod->memory();
    for (int id : kCandidates) {
        const Snapshot now = read_snapshot(id);
        if (g_have_last && now != g_last[static_cast<std::size_t>(id)]) {
            const Snapshot& was = g_last[static_cast<std::size_t>(id)];
            logf("tick %llu level %d item %d changed: owned %u->%u new %u->%u row %u->%u ammo %d->%d "
                 "xp %d->%d mods 0x%02X->0x%02X c45 %u->%u",
                 static_cast<unsigned long long>(g_tick), g_mod->loaded_level(), id, was.owned,
                 now.owned, was.is_new, now.is_new, was.row, now.row, was.ammo, now.ammo, was.xp,
                 now.xp, was.mods, now.mods, was.chunk45, now.chunk45);
        }
        g_last[static_cast<std::size_t>(id)] = now;
    }
    g_have_last = true;

    const int hand = m.read<std::int32_t>(g_disc->hero + r2::kHeroItemInHand);
    if (hand != g_last_hand) {
        if (is_candidate(hand) || g_trace_all) {
            logf("tick %llu level %d item in hand %d -> %d", static_cast<unsigned long long>(g_tick),
                 g_mod->loaded_level(), g_last_hand, hand);
        }
        g_last_hand = hand;
    }

    std::string places = candidate_places();
    if (places != g_last_places) {
        logf("tick %llu level %d candidate places: %s", static_cast<unsigned long long>(g_tick),
             g_mod->loaded_level(), places.empty() ? "none" : places.c_str());
        g_last_places = std::move(places);
    }
}

void on_tick() {
    ++g_tick;
    const int level = g_mod->loaded_level();
    if (level != g_last_level) {
        logf("tick %llu level %d -> %d", static_cast<unsigned long long>(g_tick), g_last_level, level);
        g_last_level = level;
        // Wait a few ticks for the level's start (level_grant_starting_items, the list filter).
        g_dump_wait = level >= 0 ? 10 : 0;
    }
    if (g_dump_wait > 0 && --g_dump_wait == 0 && g_mod->weapon_record(30) != 0) {
        dump_level();
    }
    watch();
}

// ---- 3: item calls with a candidate id ----

void note_call(const char* what, int id, int extra) {
    if (is_candidate(id) || g_trace_all) {
        logf("tick %llu level %d %s(%d%s%s)", static_cast<unsigned long long>(g_tick),
             g_mod->loaded_level(), what, id, extra == INT32_MIN ? "" : ", ",
             extra == INT32_MIN ? "" : std::to_string(extra).c_str());
    }
}

void load(openrac::Mod& mod) {
    if (mod.game() != "rac2") {
        throw openrac::Error("the borrowed-id probe is for Ratchet & Clank: Going Commando");
    }
    g_disc = r2::find_disc(mod.version());
    if (g_disc == nullptr) {
        throw openrac::Error("unknown Going Commando disc: " + std::string(mod.version()));
    }
    g_mod = &mod;
    g_trace_all = mod.setting<bool>("trace_all_items");

    namespace h = openrac::rac2;
    mod.hook<h::Item_Give>([](auto original, std::int32_t id) {
        note_call("Item_Give", id, INT32_MIN);
        original(id);
    });
    mod.hook<h::Item_Equip>([](auto original, std::int32_t id) {
        const std::int32_t made = original(id);
        note_call("Item_Equip", id, made);
        return made;
    });
    mod.hook<h::Weapon_TakeAmmo>([](auto original, std::int32_t item, std::int32_t amount) {
        // item -1 is the one in hand: resolve it for the log.
        const int resolved = item >= 0 ? item
                                       : g_mod->memory().read<std::int32_t>(g_disc->hero + r2::kHeroItemInHand);
        if (is_candidate(resolved)) note_call("Weapon_TakeAmmo", resolved, amount);
        return original(item, amount);
    });
    mod.hook<h::Weapon_LevelUp>([](auto original, std::int32_t id) {
        note_call("Weapon_LevelUp", id, INT32_MIN);
        original(id);
    });
    mod.hook<h::Item_Upgrade>([](auto original, std::int32_t id) {
        const std::int32_t moved = original(id);
        note_call("Item_Upgrade", id, moved);
        return moved;
    });

    mod.on_frame([] { on_tick(); });

    logf("loaded on %s: watching ids 0 1 6 11 15 33 34 35 40 47 48 52 (read-only)", g_disc->version);
}

}  // namespace

OPENRAC_MOD_CPP("openrac-weapons-id-probe", "0.1.0", load)
