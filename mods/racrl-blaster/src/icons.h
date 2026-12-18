// SPDX-License-Identifier: GPL-3.0-or-later
// GC US HUD. Extend the four resident tables together in GC's own level arena.
// Native GetIconFrame and GetFrameTexture still perform lookup, upload and draw.

static int portrait_from(const unsigned char *planes) {
    static uint8_t pixels[4096];
    for (int j = 0; j < 1024; j++) {
        int index = planes[j + 1024];
        if ((index & 24) == 8 || (index & 24) == 16)
            index ^= 24;
        const unsigned char *p = planes + 4 * index;
        for (int i = 0; i < 3; i++)
            pixels[j * 4 + i] = p[i];
        pixels[j * 4 + 3] = p[3] >= 128 ? 255 : 2 * p[3];
    }
    openrac_overlay_image spec = {sizeof spec, 32, 32, pixels, OPENRAC_OVERLAY_IMAGE_SMOOTH};
    return api->overlay_image_create(self, &spec);
}
static int install_icon(int key, const unsigned char *planes, int *portrait) {
    unsigned hp = api->relocate_data(0x1b1888);
    unsigned g = I(hp), elem = I(hp + 4), pairs = I(hp + 8), images = I(hp + 12),
             colors = I(hp + 16);
    unsigned (*alloc)(int, int, int, int) = (void *)api->function("func_0028B2B8");
    if (!alloc || !valid(g) || !valid(elem) || !valid(pairs) || !valid(images) || !valid(colors))
        return 0;
    int n = H(g), p = H(g + 2), c = I(g + 36), t = I(g + 68);
    if (n < 1 || n > 256 || p < 1 || p > 1024 || c < 1 || c > 256 || t < 1 || t > 512)
        return 0;
    LOG("icons n=%d p=%d c=%d t=%d end=%d room=%d\n", n, p, c, t, H(elem + 8 * (n - 1)),
        I(hp - 4) - I(hp - 8));
    int last = -1;
    for (int i = 0; i < n; i++) {
        int id = H(elem + i * 8);
        if (id == key)
            return 0;
        if (id == 65535) {
            last = i;
            break;
        }
    }
    if (last < 0 || pairs - elem != 8u * n || colors - pairs != 4u * p || images - colors != 8u * c)
        return 0;
    // Insert at the end of the always-resident second group. Later banks
    // must keep their ranges when linked and unlinked on a menu change.
    int cp = I(g + 24), tp = I(g + 56);
    if (cp <= 0 || cp > c || tp <= 0 || tp > t)
        return 0;
    for (int i = 2; i <= 4; i++)
        if (I(g + 20 + i * 4) < cp || I(g + 52 + i * 4) < tp)
            return 0;
    int bytes = 2048 + (n + 1) * 8 + (p + 1) * 4 + (t + c + 2) * 8;
    if (I(hp - 4) - I(hp - 8) < bytes + 4096)
        return 0;
    unsigned mem = alloc(bytes, 0, 0, 0);
    if (!valid(mem) || !valid(mem + bytes))
        return 0;
    unsigned e = mem + 2048, q = e + 8 * (n + 1), a = q + 4 * (p + 1), b0 = a + 8 * (t + 1);
    for (int i = 0; i < 2048; i++)
        B(mem + i) = planes[i];
    for (int i = 0; i < 8 * n; i++)
        B(e + i + (i >= last * 8 ? 8 : 0)) = B(elem + i);
    for (int i = 0; i < p; i++) {
        unsigned from = pairs + i * 4;
        int clut = H(from), img = H(from + 2);
        H(q + 4 * i) = clut + (clut >= cp && clut < c);
        H(q + 4 * i + 2) = img + (img >= tp && img < t);
    }
    for (int i = 0; i < 8 * t; i++)
        B(a + i + (i >= 8 * tp ? 8 : 0)) = B(images + i);
    for (int i = 0; i < 8 * c; i++)
        B(b0 + i + (i >= 8 * cp ? 8 : 0)) = B(colors + i);
    I(e + last * 8) = key | (1 << 16);
    I(e + last * 8 + 4) = p;
    H(q + 4 * p) = cp;
    H(q + 4 * p + 2) = tp;
    I(b0 + cp * 8) = mem;
    I(b0 + cp * 8 + 4) = 0;
    I(a + tp * 8) = mem + 1024;
    I(a + tp * 8 + 4) = 0x05050000;
    // SetupGifPaging uses the cumulative limits to invalidate the addresses
    // on each page. Missing these leaves stale glyphs in place of the icon.
    for (int i = 1; i <= 4; i++) {
        I(g + 20 + i * 4)++;
        I(g + 52 + i * 4)++;
    }
    I(hp + 4) = e;
    I(hp + 8) = q;
    I(hp + 12) = a;
    I(hp + 16) = b0;
    if (*portrait < 0)
        *portrait = portrait_from(planes);
    LOG("icon key=%d pair=%d bytes=%d address=%x\n", key, p, bytes, mem);
    return 1;
}
