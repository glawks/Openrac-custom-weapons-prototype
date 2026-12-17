// SPDX-License-Identifier: GPL-3.0-or-later
// Resolve the shooter at hit delivery, never from the hand at death.
static int source_item(int token) {
    for (int j = 0; j < registry.used; j++)
        if (registry.list[j].source == token && binding_for(registry.list[j].slot))
            return registry.list[j].slot;
    return -1;
}
typedef struct {
    unsigned m, h, uid, actor;
    int id, time, read;
    float hp;
    unsigned entry, actor_uid;
    int item;
    float damage;
} Receipt;
static Receipt receipts[32];
static unsigned next;
// A fatal hit can precede RecordDeath by many ticks. Keep accepted fatal hits
// separate from the short-lived queue matching window.
typedef struct {
    unsigned m, h, uid;
    int id, time, credit, item;
} Kill;
static Kill kills[32];
static unsigned nkill;
// Use a hidden, inert effect as a unique sender while the native hit is
// pending. No live projectile initializer or update is involved.
enum { CARRIER = 0x4a8 };
static unsigned sender(const Shot *s) {
    openrac_moby p = {.size = sizeof p, .position = {s->pos.x, s->pos.y, s->pos.z}, .scale = .01f};
    int j = api->moby_spawn(self, CARRIER, &p);
    if (j < 0) {
        LOG("no_sender t=%d id=%d rc=%d\n", ticks, s->id, j);
        return 0;
    }
    unsigned m = base + j * 256;
    if (slot(m) != j || H(m + 170) != CARRIER) {
        api->moby_kill(self, j);
        return 0;
    }
    // Keep only our new contact sender inert until the receipt is consumed.
    // Release the slot's drive before GC can recycle it. See host/play.c
    // (MOBY_UPDATE) and host/weapon_shots.c:814-817 (null update check).
    I(m + 0x64) = 0;
    if (api->moby_hide(self, j, 1) || api->moby_drive(self, j, 0)) {
        api->moby_kill(self, j);
        return 0;
    }
    return m;
}
static void deliver(const Shot *s, unsigned m, int contact) {
    if (slot(m) < 0 || m == (unsigned)s->owner)
        return;
    int item = source_item(s->source);
    if (item < 0)
        return;
    unsigned h = info(m);
    unsigned actor = sender(s);
    if (!actor)
        return;
    Receipt *r = &receipts[next++ % 32];
    *r = (Receipt){m,     h,        H(m + 0xb2),   actor, s->id,
                   ticks, 0,        h ? F(h) : -1, 0,     H(actor + 178),
                   item,  s->damage};
    V d = contact ? ray(s->dir, 1) : minus(s->pos, s->prev);
    openrac_hit hit = {.size = sizeof hit,
                       .victim = slot(m),
                       .attacker = slot(actor),
                       .mask = contact ? 0x10000 : 0x10001,
                       .damage = s->damage,
                       .position = {s->pos.x, s->pos.y, s->pos.z},
                       .velocity = {d.x, d.y, d.z}};
    int rc = api->moby_hit(self, &hit);
    unsigned ix = B(m + 0xa8);
    if (!rc && ix < 64)
        r->entry = api->relocate_data(0x1bf200) + 64 * ix;
    LOG("post t=%d id=%d token=%x owner=%x actor=%x hand=%d selected=%d slot=%d uid=%d cls=%d "
        "dmg=%.3f hp=%.3f rc=%d entry=%x contact=%d\n",
        ticks, s->id, s->source, s->owner, actor, HAND, selected, slot(m), r->uid, H(m + 170),
        hit.damage, r->hp, rc, r->entry, contact);
    if (rc) {
        api->moby_kill(self, slot(actor));
        r->m = 0;
    }
}
static uint32_t read_hit(uint32_t m, uint32_t mask, int32_t keep) {
    unsigned e = get(m, mask, keep);
    if (!active || !valid(e) || slot(m) < 0 || !valid(base))
        return e;
    unsigned src = I(e + 32);
    if (selected && slot(src) >= 0 && (H(src + 170) == 3300 || H(src + 170) == 3299))
        LOG("leak_damage t=%d cls=%d dst=%d\n", ticks, H(src + 170), slot(m));
    // A different hit read on a still-live victim supersedes a pending
    // observation. Do not claim an unrelated kill between simulation ticks.
    for (int j = 0; j < 32; j++) {
        Receipt *r = receipts + j;
        if (r->read && r->m == m && r->h && r->h == info(m) && F(r->h) > 0 &&
            (r->entry != e || r->actor != src) && F(e + 44) > 0)
            r->hp = 0;
    }
    for (int j = 0; j < 32; j++) {
        Receipt *r = receipts + j;
        if (!r->m || H(r->actor + 178) != r->actor_uid || r->entry != e ||
            (unsigned)I(e + 56) != m || r->m != m || r->uid != H(m + 178) || r->actor != src ||
            F(e + 44) != r->damage || ticks - r->time > 3 || r->read)
            continue;
        if (r->h && info(m) == r->h)
            r->hp = F(r->h);
        r->read = 1;
        LOG("received t=%d id=%d hand=%d slot=%d src=%x dmg=%.3f entry=%x\n", ticks, r->id, HAND,
            slot(m), src, F(e + 44), e);
        break;
    }
    return e;
}
static void died(uint32_t m, int32_t flags, int32_t arg) {
    int id = 0, credit = -1, item = -1;
    if (active && slot(m) >= 0) {
        for (int j = 0; j < 32; j++) {
            Kill *k = kills + j;
            if (k->m == m && k->uid == H(m + 178) && k->h == info(m) && ticks - k->time <= 240 &&
                F(k->h) <= 0) {
                id = k->id;
                credit = k->credit;
                item = k->item;
                k->m = 0;
            }
        }
        for (int j = 0; j < 32; j++) {
            Receipt *r = receipts + j;
            if (r->m == m && r->read && r->uid == H(m + 178) && ticks - r->time <= 3 && r->h &&
                info(m) == r->h && r->hp > 0 && F(r->h) <= 0) {
                id = r->id;
                item = r->item;
                credit = -1;
            }
        }
    }
    int xp = XP(30), bomb = XP(42), generic = XP(49);
    unsigned h = active ? info(m) : 0;
    int earned = item >= 0 ? XP(item) : 0;
    // GC may accept a new hit after zero HP, long before RecordDeath.
    // Only preserve a witnessed neutral lethal receipt, on this same dead
    // instance, for the reward calculation. Leave later native hits intact.
    int observed = h ? B(h + 23) : -1;
    int protect =
        id && item >= 0 && h && (credit == 255 || (credit == -1 && observed == 255)) && F(h) <= 0;
    unsigned uid = protect ? H(m + 178) : 0;
    if (protect) {
        LOG("credit t=%d slot=%d id=%d hp=%.3f observed=%d fatal=%d\n", ticks, slot(m), id, F(h),
            observed, credit);
        B(h + 23) = item;
    }
    int last = h ? B(h + 23) : -1;
    death(m, flags, arg);
    if (id)
        LOG("earned t=%d id=%d pre=%d post=%d last=%d\n", ticks, id, earned, XP(item), last);
    if (protect && slot(m) >= 0 && H(m + 178) == uid && info(m) == h && B(h + 23) == item) {
        B(h + 23) = observed;
        LOG("credit_restore t=%d slot=%d last=%d\n", ticks, slot(m), observed);
    }
    if (active && (id || xp != XP(30) || bomb != XP(42) || H(m + 170) == 2466))
        LOG("death t=%d hand=%d id=%d slot=%d last=%d xp=%d delta=%d bombdelta=%d "
            "genericdelta=%d\n",
            ticks, HAND, id, slot(m), last, xp, XP(30) - xp, XP(42) - bomb, XP(49) - generic);
}
static void inspect(void) {
    for (int j = 0; j < 32; j++) {
        Receipt *r = receipts + j;
        if (!r->m)
            continue;
        if (r->read || ticks - r->time > 3) {
            if (slot(r->m) >= 0 && H(r->m + 178) == r->uid && r->h && info(r->m) == r->h) {
                // GC decides the effective damage. A one-hit enemy can drop
                // from 1 to zero even when the queued damage was only 0.25.
                if (r->read && r->hp > 0 && F(r->h) <= 0)
                    kills[nkill++ % 32] =
                        (Kill){r->m, r->h, r->uid, r->id, ticks, B(r->h + 23), r->item};
                LOG("hp t=%d id=%d read=%d before=%.3f after=%.3f last=%d\n", ticks, r->id, r->read,
                    r->hp, F(r->h), B(r->h + 23));
            }
            if (slot(r->actor) >= 0 && H(r->actor + 170) == CARRIER && B(r->actor + 32) < 128 &&
                H(r->actor + 178) == r->actor_uid) {
                api->moby_kill(self, slot(r->actor));
            }
            r->m = 0;
        }
    }
}
