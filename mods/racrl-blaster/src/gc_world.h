// SPDX-License-Identifier: GPL-3.0-or-later
// US GC world queries. One shared list and one collision provider.
static int slot(unsigned m) {
    return m >= base && m < end && !((m - base) % 256) ? (int)((m - base) / 256) : -1;
}
static unsigned info(unsigned m) {
    if (slot(m) < 0 || !(H(m + 0x34) & 32))
        return 0;
    unsigned p = I(m + 0x68);
    if (!valid(p))
        return 0;
    unsigned t = I(p);
    return valid(t) ? t : 0;
}
static V point(unsigned m) {
    unsigned t = info(m);
    float h = t ? F(t + 16) : .5f;
    if (!(h >= .01f && h <= 5))
        h = .5f;
    return (V){F(m + 16), F(m + 20), F(m + 24) + h};
}
static unsigned line(V a, V z, int mode, unsigned ignore) {
    openrac_gaddr save;
    unsigned q = api->stack_push(32, &save);
    F(q) = a.x;
    F(q + 4) = a.y;
    F(q + 8) = a.z;
    F(q + 12) = 0;
    F(q + 16) = z.x;
    F(q + 20) = z.y;
    F(q + 24) = z.z;
    F(q + 28) = 0;
    int hit = coll(q, q + 16, mode, ignore, 0);
    api->stack_pop(save);
    if (!hit)
        return 0;
    unsigned m = I(result + 24);
    return slot(m) >= 0 ? m : 1; // terrain sentinel
}
static openrac_moby world[2048];
static int n;
static void snapshot(void) {
    n = api->moby_list(world, 2048);
    if (n > 2048)
        n = 2048;
}
static unsigned enemy(int i) {
    openrac_moby *o = world + i;
    if (!(o->flags & OPENRAC_MOBY_CREATURE) ||
        (o->flags & (OPENRAC_MOBY_DEAD | OPENRAC_MOBY_HIDDEN)))
        return 0;
    unsigned m = base + 256 * o->slot;
    return slot(m) >= 0 && m != HERO && B(m + 32) < 128 ? m : 0;
}
// US GC 1.01. HeroGround::u2e4 is named after the RAC1 field.
// Its offset in the GC layout is +0x324. The ground update clears it
// outside supported movement states and rejects slopes >= 45 degrees.
static float hero_ground_pitch(void) {
    float a = F(0x189e20 + 0x324);
    return absf(a) < PI * .25f ? a : 0;
}
