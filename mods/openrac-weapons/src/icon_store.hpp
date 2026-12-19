// 0.41.0 (docs/23): custom weapon icons, owned by the framework.
//
// Mods submit pixels (set_icon_pixels, or the descriptor's icon_picture); the framework keeps
// each weapon's 32 by 32, 256-colour icon in its own memory and, once per level load (in play,
// after the game's own HUD pool allocations), puts every icon that fits into the game's icon
// tables in ONE batch: one hud_alloc_mem block holding all the pictures and one new copy of the
// four tables (icons, frames, textures, palettes) with all of them added at the end of bank 1,
// as RACRL's icons.h does for one. No mod writes the tables any more.
//
// NTSC-U v1.01 addresses (level-program globals, relocated): table pointers 0x1B1888
// {+0 header (u16 icon count, scanned up to; 0.41.1 raises it), +4 icons, +8 frames, +12 textures, +16 palettes}; HUD pool cursor 0x1B1880, end
// 0x1B1884; hud_alloc_mem func_0028B2B8.
#pragma once

#include <openrac/mod.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "core/registry.hpp"
#include "weapon_picture.hpp"  // csm1

namespace icon_store {

constexpr int kSide = 32;                    // the game's icon: 32 by 32, 8 bits a texel
constexpr std::uint32_t kPictureBytes = 2048;  // 1024 palette (256 RGBA, CSM1 order) + 1024 texels
constexpr std::uint32_t kFirstKey = 61520;   // key = kFirstKey + handle (stock keys and RACRL's 61515 are below)
constexpr std::uint32_t kSpare = 512;        // left free in the HUD pool after a batch

struct Icon {
    std::array<std::uint8_t, kPictureBytes> planes{};  // as the game reads it
};

// RGBA (w by h) to the game's icon: fitted, kept in shape, into 32 by 32 (the rest see-through),
// each texel the average of an 8 by 8 grid of samples (colour weighted by opacity), then at most
// 256 colours (exact when the picture has that few; else median cut).
inline bool make(const std::uint8_t* rgba, int w, int h, Icon* out, std::string* why) {
    if (rgba == nullptr || w <= 0 || h <= 0 || w > 4096 || h > 4096) {
        *why = "no pixels, or a size out of 1..4096";
        return false;
    }
    const float scale = static_cast<float>(kSide) / static_cast<float>(std::max(w, h));
    const float bw = w * scale, bh = h * scale;
    const float bx = (kSide - bw) * 0.5f, by = (kSide - bh) * 0.5f;
    std::vector<std::array<float, 4>> px(kSide * kSide);
    constexpr int kGrid = 8;
    for (int y = 0; y < kSide; ++y)
        for (int x = 0; x < kSide; ++x) {
            float a = 0, r = 0, g = 0, b = 0;
            for (int j = 0; j < kGrid; ++j)
                for (int i = 0; i < kGrid; ++i) {
                    const float u = x + (i + 0.5f) / kGrid, v = y + (j + 0.5f) / kGrid;
                    if (u < bx || u >= bx + bw || v < by || v >= by + bh) continue;
                    const int sx = std::clamp(static_cast<int>((u - bx) / scale), 0, w - 1);
                    const int sy = std::clamp(static_cast<int>((v - by) / scale), 0, h - 1);
                    const std::uint8_t* p = rgba + (static_cast<std::size_t>(sy) * w + sx) * 4;
                    const float pa = p[3];
                    a += pa;
                    r += p[0] * pa;
                    g += p[1] * pa;
                    b += p[2] * pa;
                }
            px[static_cast<std::size_t>(y) * kSide + x] =
                a > 0 ? std::array<float, 4>{r / a, g / a, b / a, a / (kGrid * kGrid)} : std::array<float, 4>{0, 0, 0, 0};
        }
    // Each texel as the game's RGBA (alpha 0..0x80).
    auto word = [](const std::array<float, 4>& c) {
        const auto q = [](float v) { return static_cast<std::uint32_t>(std::clamp(std::lround(v), 0L, 255L)); };
        const std::uint32_t a = static_cast<std::uint32_t>(std::clamp(std::lround(c[3] * 128.0f / 255.0f), 0L, 128L));
        return a == 0 ? 0u : (q(c[0]) | q(c[1]) << 8 | q(c[2]) << 16 | a << 24);
    };
    std::vector<std::uint32_t> words(px.size());
    for (std::size_t i = 0; i < px.size(); ++i) words[i] = word(px[i]);
    std::vector<std::uint32_t> palette = words;
    std::sort(palette.begin(), palette.end());
    palette.erase(std::unique(palette.begin(), palette.end()), palette.end());
    std::vector<std::uint8_t> index(px.size());
    if (palette.size() <= 256) {
        for (std::size_t i = 0; i < px.size(); ++i)
            index[i] = static_cast<std::uint8_t>(std::lower_bound(palette.begin(), palette.end(), words[i]) - palette.begin());
    } else {
        // Median cut on (r, g, b, a), 256 boxes.
        std::vector<std::uint32_t> idx(px.size());
        for (std::size_t i = 0; i < idx.size(); ++i) idx[i] = static_cast<std::uint32_t>(i);
        struct Box { std::size_t from, to; };
        std::vector<Box> boxes{{0, idx.size()}};
        while (boxes.size() < 256) {
            int pick = -1, channel = 0;
            float widest = 0;
            for (std::size_t k = 0; k < boxes.size(); ++k) {
                if (boxes[k].to - boxes[k].from < 2) continue;
                for (int c = 0; c < 4; ++c) {
                    float mn = 1e9f, mx = -1e9f;
                    for (std::size_t i = boxes[k].from; i < boxes[k].to; ++i) {
                        const float v = px[idx[i]][static_cast<std::size_t>(c)];
                        mn = std::min(mn, v);
                        mx = std::max(mx, v);
                    }
                    if (mx - mn > widest) {
                        widest = mx - mn;
                        pick = static_cast<int>(k);
                        channel = c;
                    }
                }
            }
            if (pick < 0) break;
            Box& box = boxes[static_cast<std::size_t>(pick)];
            const std::size_t mid = (box.from + box.to) / 2;
            std::nth_element(idx.begin() + static_cast<std::ptrdiff_t>(box.from), idx.begin() + static_cast<std::ptrdiff_t>(mid),
                             idx.begin() + static_cast<std::ptrdiff_t>(box.to), [&](std::uint32_t l, std::uint32_t r) {
                                 return px[l][static_cast<std::size_t>(channel)] < px[r][static_cast<std::size_t>(channel)];
                             });
            const Box second{mid, box.to};
            box.to = mid;
            boxes.push_back(second);
        }
        palette.assign(boxes.size(), 0);
        for (std::size_t k = 0; k < boxes.size(); ++k) {
            std::array<float, 4> s{0, 0, 0, 0};
            for (std::size_t i = boxes[k].from; i < boxes[k].to; ++i)
                for (int c = 0; c < 4; ++c) s[static_cast<std::size_t>(c)] += px[idx[i]][static_cast<std::size_t>(c)];
            const float n = static_cast<float>(std::max<std::size_t>(1, boxes[k].to - boxes[k].from));
            for (auto& v : s) v /= n;
            palette[k] = word(s);
            for (std::size_t i = boxes[k].from; i < boxes[k].to; ++i) index[idx[i]] = static_cast<std::uint8_t>(k);
        }
    }
    out->planes.fill(0);
    for (std::size_t k = 0; k < palette.size(); ++k) {
        const std::size_t at = static_cast<std::size_t>(weapon_picture::csm1(static_cast<int>(k))) * 4;
        for (int c = 0; c < 4; ++c) out->planes[at + static_cast<std::size_t>(c)] = static_cast<std::uint8_t>(palette[k] >> (8 * c));
    }
    std::copy(index.begin(), index.end(), out->planes.begin() + 1024);
    why->clear();
    return true;
}

struct Store {
    std::function<void(const std::string&)> log;
    // Called for each weapon installed this level, with its key.
    std::function<void(orw::Handle, std::uint32_t)> installed;

    static std::uint32_t key_of(orw::Handle h) { return kFirstKey + h; }

    void set(orw::Handle h, const Icon& icon) {
        if (icons.size() <= h) {
            icons.resize(h + 1);
            have.resize(h + 1, false);
        }
        icons[h] = icon;
        have[h] = true;
    }
    bool has(orw::Handle h) const { return h < have.size() && have[h]; }
    std::size_t count() const { return static_cast<std::size_t>(std::count(have.begin(), have.end(), true)); }

    // Once per level load, in play: one batch for every icon that fits, in `order` (most wanted
    // first; handles without an icon are skipped).
    void tick(openrac::Mod& mod, std::uint32_t loads, bool playing, int level, const std::vector<orw::Handle>& order) {
        if (!playing || level < 0 || loads == done || count() == 0) return;
        done = loads;
        install(mod, level, order);
    }

private:
    std::vector<Icon> icons;  // by handle
    std::vector<bool> have;
    std::uint32_t done = ~0u;
    using Alloc = std::uint32_t (*)(int, int, int, int);
    Alloc alloc = nullptr;
    bool alloc_tried = false;

    static bool valid(std::uint32_t a) { return a >= 0x100000 && a < 0x1FFFF00; }

    void install(openrac::Mod& mod, int level, const std::vector<orw::Handle>& order) {
        const auto mem = mod.memory();
        char b[320];
        const std::uint32_t hp = mod.relocate(0x001B1888u);
        const std::uint32_t pool_at = mod.relocate(0x001B1880u), pool_end_at = mod.relocate(0x001B1884u);
        if (!alloc_tried) {
            alloc_tried = true;
            alloc = mod.function<Alloc>("func_0028B2B8");
            if (log) log(alloc ? "icons: hud_alloc_mem found" : "icons: hud_alloc_mem not found on this disc");
        }
        auto fail = [&](const std::string& why) {
            if (log) log("icons for level " + std::to_string(level) + ": none installed: " + why);
        };
        if (!alloc) return fail("no hud_alloc_mem");
        if (!valid(hp) || !valid(pool_at)) return fail("tables not found");
        const std::uint32_t g = mem.read<std::uint32_t>(hp), elem = mem.read<std::uint32_t>(hp + 4),
                            frames = mem.read<std::uint32_t>(hp + 8), textures = mem.read<std::uint32_t>(hp + 12),
                            palettes = mem.read<std::uint32_t>(hp + 16);
        if (!valid(g) || !valid(elem) || !valid(frames) || !valid(textures) || !valid(palettes))
            return fail("tables not found");
        const int n = mem.read<std::uint16_t>(g), p = mem.read<std::uint16_t>(g + 2);
        const int c = mem.read<std::int32_t>(g + 36), t = mem.read<std::int32_t>(g + 68);
        if (n < 1 || n > 256 || p < 1 || p > 1024 || c < 1 || c > 256 || t < 1 || t > 512)
            return fail("table counts out of range");
        // The terminator, and any of our keys already there (the tables were not rebuilt).
        int last = -1;
        std::vector<orw::Handle> present;
        for (int i = 0; i < n; ++i) {
            const std::uint32_t id = mem.read<std::uint16_t>(elem + 8u * i);
            if (id == 0xFFFF) {
                last = i;
                break;
            }
            if (id >= kFirstKey && id - kFirstKey < icons.size() && have[id - kFirstKey]) present.push_back(id - kFirstKey);
        }
        if (!present.empty()) {
            for (orw::Handle h : present)
                if (installed) installed(h, key_of(h));
            return fail(std::to_string(present.size()) + " already in the tables (kept)");
        }
        if (last < 0 || frames - elem != 8u * n || palettes - frames != 4u * p || textures - palettes != 8u * c)
            return fail("tables not laid out as expected");
        const int cp = mem.read<std::int32_t>(g + 24), tp = mem.read<std::int32_t>(g + 56);
        if (cp <= 0 || cp > c || tp <= 0 || tp > t) return fail("bank 1 totals out of range");
        for (int i = 2; i <= 4; ++i)
            if (mem.read<std::int32_t>(g + 20 + i * 4) < cp || mem.read<std::int32_t>(g + 52 + i * 4) < tp)
                return fail("later bank totals below bank 1's");
        std::vector<orw::Handle> want;
        for (orw::Handle h : order)
            if (has(h) && std::find(want.begin(), want.end(), h) == want.end()) want.push_back(h);
        const auto tables_bytes = [&](std::uint32_t k) { return 8u * (n + k) + 4u * (p + k) + 8u * (t + k) + 8u * (c + k); };
        const std::uint32_t pool = mem.read<std::uint32_t>(pool_at), pool_end = mem.read<std::uint32_t>(pool_end_at);
        const std::int64_t free_before = static_cast<std::int64_t>(pool_end) - static_cast<std::int64_t>(pool);
        std::uint32_t k = static_cast<std::uint32_t>(want.size());
        while (k > 0 && static_cast<std::int64_t>(kPictureBytes * k + tables_bytes(k) + kSpare) > free_before) --k;
        if (k == 0) {
            std::snprintf(b, sizeof b, "the HUD pool has %lld bytes free; one icon needs %u (tables %u + picture %u) + %u spare",
                          static_cast<long long>(free_before), kPictureBytes + tables_bytes(1), tables_bytes(1), kPictureBytes, kSpare);
            return fail(b);
        }
        const std::uint32_t bytes = kPictureBytes * k + tables_bytes(k);
        const std::uint32_t block = alloc(static_cast<int>(bytes), 0, 0, 0);
        if (!valid(block) || !valid(block + bytes)) return fail("hud_alloc_mem gave no block");
        const std::uint32_t e = block + kPictureBytes * k, q = e + 8u * (n + k), a = q + 4u * (p + k), b0 = a + 8u * (t + k);
        // Pictures.
        for (std::uint32_t j = 0; j < k; ++j)
            std::memcpy(mem.pointer(block + kPictureBytes * j), icons[want[j]].planes.data(), kPictureBytes);
        // Icons: the stock ones, ours before the terminator, then the terminator (and any after it).
        for (int i = 0; i < n; ++i) {
            const std::uint32_t to = static_cast<std::uint32_t>(i < last ? i : i + static_cast<int>(k));
            mem.write<std::uint32_t>(e + 8u * to, mem.read<std::uint32_t>(elem + 8u * i));
            mem.write<std::uint32_t>(e + 8u * to + 4, mem.read<std::uint32_t>(elem + 8u * i + 4));
        }
        // Frames: later banks' palettes and textures move up by k.
        for (int i = 0; i < p; ++i) {
            int clut = mem.read<std::uint16_t>(frames + 4u * i), img = mem.read<std::uint16_t>(frames + 4u * i + 2);
            if (clut >= cp && clut < c) clut += static_cast<int>(k);
            if (img >= tp && img < t) img += static_cast<int>(k);
            mem.write<std::uint16_t>(q + 4u * i, static_cast<std::uint16_t>(clut));
            mem.write<std::uint16_t>(q + 4u * i + 2, static_cast<std::uint16_t>(img));
        }
        for (int i = 0; i < t; ++i) {
            const std::uint32_t to = static_cast<std::uint32_t>(i < tp ? i : i + static_cast<int>(k));
            mem.write<std::uint32_t>(a + 8u * to, mem.read<std::uint32_t>(textures + 8u * i));
            mem.write<std::uint32_t>(a + 8u * to + 4, mem.read<std::uint32_t>(textures + 8u * i + 4));
        }
        for (int i = 0; i < c; ++i) {
            const std::uint32_t to = static_cast<std::uint32_t>(i < cp ? i : i + static_cast<int>(k));
            mem.write<std::uint32_t>(b0 + 8u * to, mem.read<std::uint32_t>(palettes + 8u * i));
            mem.write<std::uint32_t>(b0 + 8u * to + 4, mem.read<std::uint32_t>(palettes + 8u * i + 4));
        }
        for (std::uint32_t j = 0; j < k; ++j) {
            const std::uint32_t pic = block + kPictureBytes * j;
            mem.write<std::uint32_t>(e + 8u * (last + j), key_of(want[j]) | (1u << 16));  // id, 1 frame
            mem.write<std::uint32_t>(e + 8u * (last + j) + 4, static_cast<std::uint32_t>(p) + j);  // its first frame
            mem.write<std::uint16_t>(q + 4u * (p + j), static_cast<std::uint16_t>(cp + static_cast<int>(j)));
            mem.write<std::uint16_t>(q + 4u * (p + j) + 2, static_cast<std::uint16_t>(tp + static_cast<int>(j)));
            mem.write<std::uint32_t>(a + 8u * (tp + j), pic + 1024);
            mem.write<std::uint32_t>(a + 8u * (tp + j) + 4, 0x05050000u);  // 32 by 32
            mem.write<std::uint32_t>(b0 + 8u * (cp + j), pic);
            mem.write<std::uint32_t>(b0 + 8u * (cp + j) + 4, 0);
        }
        // 0.41.1: the icon count too. Hud_GetIconIndex scans only that many entries (0.41.0 left it,
        // as RACRL's one icon at the old terminator's place fits within it; a second and third were
        // past the count, so the game drew the terminator's frame, a crosshair, for the third).
        mem.write<std::uint16_t>(g, static_cast<std::uint16_t>(n + static_cast<int>(k)));
        // Bank totals (SetupGifPaging and LinkHudBank use them), then the tables themselves.
        for (int i = 1; i <= 4; ++i) {
            mem.write<std::int32_t>(g + 20 + i * 4, mem.read<std::int32_t>(g + 20 + i * 4) + static_cast<std::int32_t>(k));
            mem.write<std::int32_t>(g + 52 + i * 4, mem.read<std::int32_t>(g + 52 + i * 4) + static_cast<std::int32_t>(k));
        }
        mem.write<std::uint32_t>(hp + 4, e);
        mem.write<std::uint32_t>(hp + 8, q);
        mem.write<std::uint32_t>(hp + 12, a);
        mem.write<std::uint32_t>(hp + 16, b0);
        const std::int64_t free_after = static_cast<std::int64_t>(mem.read<std::uint32_t>(pool_end_at)) -
                                        static_cast<std::int64_t>(mem.read<std::uint32_t>(pool_at));
        std::snprintf(b, sizeof b,
                      "icons for level %d: %u of %zu installed in one block of %u bytes at %x (pictures %u, tables %u: "
                      "%d icons, %d frames, %d palettes, %d textures); HUD pool free %lld -> %lld",
                      level, k, want.size(), bytes, block, kPictureBytes * k, tables_bytes(k), n, p, c, t,
                      static_cast<long long>(free_before), static_cast<long long>(free_after));
        if (log) log(b);
        for (std::uint32_t j = 0; j < k; ++j)
            if (installed) installed(want[j], key_of(want[j]));
        if (k < want.size() && log) {
            std::string rest;
            for (std::size_t j = k; j < want.size(); ++j) rest += (rest.empty() ? "" : ", ") + std::to_string(want[j]);
            log("icons for level " + std::to_string(level) + ": no room for handles " + rest + " (their look's icon)");
        }
    }
};

}  // namespace icon_store
