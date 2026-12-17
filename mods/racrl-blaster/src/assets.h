// SPDX-License-Identifier: GPL-3.0-or-later
// RACRL adapter for the US data prepared by OpenRAC 1.2.0.
// Only reads the declared RAC1 game. Prop and sound handles need plugin-relative
// files, so cache those in our own local/ folder. HUD and socket stay in memory.
typedef uint16_t Wide;
typedef void *Handle;
extern unsigned char __ImageBase;
extern unsigned GetModuleFileNameW(void *, Wide *, unsigned);
extern int MultiByteToWideChar(unsigned, unsigned, const char *, int, Wide *, int);
extern int CreateDirectoryW(const Wide *, void *);
extern Handle CreateFileW(const Wide *, unsigned, unsigned, void *, unsigned, unsigned, void *);
extern int ReadFile(Handle, void *, unsigned, unsigned *, void *);
extern int WriteFile(Handle, const void *, unsigned, unsigned *, void *);
extern unsigned GetFileSize(Handle, unsigned *);
extern unsigned SetFilePointer(Handle, int, int *, unsigned);
extern int CloseHandle(Handle);
extern unsigned GetLastError(void); // Port: says why a cache file failed
extern double strtod(const char *, char **), acos(double);
extern void *memcpy(void *, const void *, size_t);
#define BAD_FILE ((Handle)(intptr_t)-1)

enum { PATH_LIMIT = 2048 };
static Wide game_root[PATH_LIMIT], plugin_root[PATH_LIMIT], path_buf[PATH_LIMIT];
static uint8_t hud_icon[2048];
static V barrel[30];
#include "barrel.h"
#include "local_files.h"

static int roots(void) {
    static char src[4096];
    if (api->game_data_dir(self, "rac1", src, sizeof src) <= 0 ||
        !MultiByteToWideChar(65001, 8, src, -1, game_root, PATH_LIMIT))
        return 0;
    // Port: ask the port for its plugins folder first. The DLL's own path is only the
    // fallback, since the port may load the library from somewhere else.
    static char own[1024];
    if (api->plugins_folder && api->plugins_folder(own, sizeof own - 32) > 0) {
        sprintf(own + strlen(own), "\\racrl-blaster");
        INFO("plugin folder: %s", own);
        return MultiByteToWideChar(65001, 8, own, -1, plugin_root, PATH_LIMIT) > 0;
    }
    // lib/windows-x86_64/blaster.dll is specified in openrac-mod.json.
    unsigned len = GetModuleFileNameW(&__ImageBase, plugin_root, PATH_LIMIT);
    if (!len || len >= PATH_LIMIT)
        return 0;
    for (int part = 0; part < 3; part++) {
        while (len && plugin_root[len - 1] != '\\' && plugin_root[len - 1] != '/')
            --len;
        if (!len)
            return 0;
        plugin_root[--len] = 0;
    }
    return len > 0;
}
// Only fixed, short ASCII suffixes from the table below.
static int path_for(const Wide *root, const char *suffix) {
    int i = 0;
    for (; root[i]; i++)
        path_buf[i] = root[i];
    if (i >= PATH_LIMIT - 2)
        return 0;
    path_buf[i++] = '\\';
    for (; *suffix; suffix++) {
        if (i >= PATH_LIMIT - 1)
            return 0;
        path_buf[i++] = *suffix == '/' ? '\\' : *suffix;
    }
    path_buf[i] = 0;
    return 1;
}

static int read_part(unsigned start, unsigned bytes, void *dst, int entire) {
    Handle file = CreateFileW(path_buf, 0x80000000, 1, NULL, 3, 0, NULL); // OPEN_EXISTING
    if (file == BAD_FILE)
        return 0;
    unsigned high = 0, n = 0, size = GetFileSize(file, &high);
    int ok = !high && size >= start + bytes && (!entire || size == bytes) &&
             SetFilePointer(file, (int)start, NULL, 0) == start &&
             ReadFile(file, dst, bytes, &n, NULL) && n == bytes;
    CloseHandle(file);
    return ok;
}

// FNV-1a detects layout/version mismatches before applying offsets.
// It is not an authenticity check. Use data from a trusted local installation.
static int prepared(const char *name, unsigned start, unsigned size, uint64_t expected,
                    uint8_t *dst) {
    if (!path_for(game_root, name) || !read_part(start, size, dst, start == 0))
        return 0;
    uint64_t hash = 14695981039346656037ULL;
    for (unsigned i = 0; i < size; i++)
        hash = (hash ^ dst[i]) * 1099511628211ULL;
    return hash == expected;
}
static int cache_file(const char *name, const uint8_t *data, unsigned size) {
    static uint8_t existing[117516];
    if (size > sizeof existing || !path_for(plugin_root, name))
        return 0;
    Handle file = CreateFileW(path_buf, 0x40000000, 0, NULL, 1, 0, NULL); // CREATE_NEW
    if (file == BAD_FILE) {
        unsigned why = GetLastError();
        if (!read_part(0, size, existing, 1)) {
            INFO("cache %s: cannot create (error %u) or read it back", name, why);
            return 0;
        }
        for (unsigned i = 0; i < size; i++)
            if (data[i] != existing[i]) {
                INFO("cache %s: a different file is there already; delete it", name);
                return 0;
            }
        return 1;
    }
    unsigned written = 0;
    int ok = WriteFile(file, data, size, &written, NULL) && written == size;
    if (!ok)
        INFO("cache %s: write failed (error %u)", name, GetLastError());
    return CloseHandle(file) && ok;
}

// Narrow translation of OpenRAC extractor/formats.py wad().
// See notices/OpenRAC-extractor.txt (MIT). Only the prepared US HUD bank is used.
static int unpack_hud(const uint8_t *src, unsigned size) {
    static uint8_t dst[326912];
    if (size < 16 || src[0] != 'W' || src[1] != 'A' || src[2] != 'D')
        return 0;
    unsigned end;
    memcpy(&end, src + 3, 4);
    if (end < 17 || end > size)
        return 0;
    unsigned pos = 16, out = 0;
    int match = 0;
    if (src[pos] > 17) {
        unsigned n = src[pos++] - 17;
        if (n > end - pos)
            return 0;
        memcpy(dst, src + pos, n);
        pos += n;
        out = n;
        match = 1;
    }
    while (pos < end) {
        unsigned tag = src[pos++], literals = 0;
        if (tag < 16) {
            if (match || (!tag && pos >= end))
                return 0;
            literals = tag ? tag + 3 : src[pos++] + 18;
        } else {
            unsigned dist, count;
            if (tag >= 64) {
                if (pos >= end)
                    return 0;
                dist = 1 + ((tag >> 2) & 7) + 8 * src[pos++];
                count = (tag >> 5) + 1;
            } else {
                unsigned mask = tag >= 32 ? 31 : 7;
                count = tag & mask;
                if (!count) {
                    if (pos >= end)
                        return 0;
                    count = src[pos++] + mask;
                }
                if (end - pos < 2)
                    return 0;
                dist = (src[pos] >> 2) + 64 * src[pos + 1];
                pos += 2;
                if (tag >= 32) {
                    dist++;
                    count += 2;
                } else {
                    dist += (tag & 8) * 2048;
                    if (dist) {
                        dist += 0x4000;
                        count += 2;
                    } else if (count == 1)
                        count = 0;
                    else {
                        pos = 16 + ((pos - 16 + 8191) & ~8191u);
                        if (pos > end)
                            return 0;
                        match = 0;
                        continue;
                    }
                }
            }
            if (dist > out || count > sizeof dst - out)
                return 0;
            for (unsigned i = 0; i < count; i++, out++)
                dst[out] = dst[out - dist];
            literals = src[pos - 2] & 3;
        }
        if (literals > end - pos || literals > sizeof dst - out)
            return 0;
        memcpy(dst + out, src + pos, literals);
        out += literals;
        pos += literals;
        match = literals != 0;
    }
    if (out != sizeof dst)
        return 0;
    // Frame 60015, first pair of palette and 32x32 indexed pixels.
    memcpy(hud_icon, dst + 5120, 1024);
    memcpy(hud_icon + 1024, dst + 57344, 1024);
    return 1;
}

// Class 168 tone remap in the prepared level 01 bank, ordered by cue slot.
// ADPCM predictor adapted from extractor/audio.py (MIT, see notices).
static int prepare_audio(void) {
    static const struct {
        unsigned offset, len, rate;
        uint64_t check;
    } cues[] = {{2519860, 4976, 22050, 0xdf6fe7abecd5f448ULL},
                {2524852, 5664, 22050, 0x7f7869f8d6246baaULL},
                {2530532, 4912, 22050, 0x7175c756a9d47a28ULL},
                {2535460, 5536, 16564, 0xc680a759546f640aULL}};
    static const int p[] = {0, 60, 115, 98, 122}, q[] = {0, 0, -52, -55, -60};
    static uint8_t data[5664], wav[44 + 5664 / 16 * 28 * 2];
    for (int k = 0; k < 4; k++) {
        if (!prepared("iso_data/rac1/lumps/levels/01/data.bin", cues[k].offset, cues[k].len,
                      cues[k].check, data))
            return 0;
        int h1 = 0, h2 = 0;
        unsigned bytes = 0, rate = cues[k].rate;
        for (unsigned j = 0; j < cues[k].len; j += 16) {
            int shift = data[j] & 15, f = data[j] >> 4;
            if (f > 4)
                f = 4;
            for (unsigned s = 0; s < 28; s++) {
                int nibble = (data[j + 2 + s / 2] >> (4 * (s % 2))) & 15;
                if (nibble >= 8)
                    nibble -= 16;
                int value = ((nibble * 4096) >> shift) + ((p[f] * h1 + q[f] * h2 + 32) >> 6);
                h2 = h1;
                h1 = value > 32767 ? 32767 : value < -32768 ? -32768 : value;
                // Cue 1 wraps to zero in the SDK. Omit the silent pre-loop block.
                if (k == 1 && !j)
                    continue;
                wav[44 + bytes++] = (uint8_t)h1;
                wav[44 + bytes++] = (uint8_t)(h1 >> 8);
            }
        }
        unsigned riff[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16,   0x00010001,
                             rate,       rate * 2,   0x00100002, 0x61746164, bytes};
        memcpy(wav, riff, 44);
        char name[32];
        sprintf(name, "local/cue%d.wav", k);
        if (!cache_file(name, wav, 44 + bytes))
            return 0;
    }
    return 1;
}
static int prepare_assets(void) {
    static uint8_t buf[161792];
    if (!roots()) {
        fail("Prepare RAC1 US in the same OpenRAC installation as GC.");
        return 0;
    }
    const char *folders[] = {"local", "local/mobys", "local/textures"};
    for (int i = 0; i < 3; i++) {
        if (!path_for(plugin_root, folders[i]))
            return 0;
        CreateDirectoryW(path_buf, NULL); // may exist, cache_file verifies each file
    }
    static const struct {
        const char *name;
        unsigned size;
        uint64_t check;
    } model[] = {{"mobys/moby_168.glb", 117516, 0xa122722e4bfdb625ULL},
                 {"textures/moby_0023.png", 8926, 0xcd5b85d4d245e8deULL},
                 {"textures/metal_chrome.png", 8341, 0x9fa41e2a3d92cbdaULL}};
    for (int i = 0; i < 3; i++) {
        char name[128];
        sprintf(name, "port/ntsc/level_00/%s", model[i].name);
        if (!prepared(name, 0, model[i].size, model[i].check, buf) || (!i && !sample_barrel(buf))) {
            fail("Expected original prepared US RAC1 level 00 Blaster files (OpenRAC 1.2.0).");
            return 0;
        }
        sprintf(name, "local/%s", model[i].name);
        if (!cache_file(name, buf, model[i].size)) {
            fail("Cannot create or verify model cache. Check mod folder permissions or reinstall.");
            return 0;
        }
    }
    // Port: the billboard the bolts and sparks are drawn with (see local_files.h).
    if (!cache_file("local/falloff.png", falloff_png, sizeof falloff_png) ||
        !cache_file("local/falloff.glb", falloff_glb, sizeof falloff_glb)) {
        fail("Cannot write the bolt billboard into the mod folder.");
        return 0;
    }
    if (!prepared("iso_data/rac1/lumps/global/hud_banks/001.bin", 0, sizeof buf,
                  0xc3cf1ed584631a49ULL, buf) ||
        !unpack_hud(buf, sizeof buf)) {
        fail("Missing or incompatible US RAC1 HUD bank.");
        return 0;
    }
    if (!prepare_audio()) {
        fail("Check RAC1 US level 01 sound bank and writable plugin-local cache.");
        return 0;
    }
    return 1;
}
