// SPDX-License-Identifier: GPL-3.0-or-later
// Blaster movement, collision response, muzzle selection and launches.
static void step(Shot *s) {
    advance(s);
    V p = s->pos;
    if (!s->life || p.x < 0 || p.y < 0 || p.z < 0 || xy(minus(p, camera)) > 64 ||
        HERO != (unsigned)s->owner) {
        LOG("end t=%d id=%d life=%d\n", ticks, s->id, s->life);
        s->life = 0;
        return;
    }
    if (rnd() < .2f) {
        V v = ray((Angles){s->dir.yaw + PI / 2, 0}, 1);
        float a = rnd() * 2 * PI;
        emit(p, scale(plus(scale(v, (float)cos(a)), (V){0, 0, (float)sin(a)}), 2), 8, .18f,
             0xffb24f, .94f);
    }
    unsigned m = line(s->prev, p, 0, s->owner);
    if (m) {
        LOG("impact t=%d id=%d hand=%d at=%x cls=%d life=%d\n", ticks, s->id, HAND, m,
            slot(m) >= 0 ? H(m + 170) : -1, s->life);
        int surface = material();
        if (m != 1 && m != s->near_hit)
            deliver(s, m, 0);
        if (surface == 0) {
            if (s->life > 3)
                s->life = 3;
            LOG("water t=%d id=%d life=%d\n", ticks, s->id, s->life);
            return;
        }
        impact_fx(s->prev, ray(s->dir, 1));
        s->life = 0;
    }
}
static void target_and_fire(int id, openrac_pose *pose) {
    snapshot();
    V origin = {pose->position[0], pose->position[1], pose->position[2]};
    Angles dir = {pose->rotation[2], 0};

    V muzzle = plus(plus(origin, ray((Angles){dir.yaw, 0}, .7f)),
                    ray((Angles){dir.yaw - PI / 2, 0}, .15f));
    muzzle.z += .8f;
    if (hidden) {
        muzzle = socket_point();
    }
    // Read once so the targeting probe and the launch see the same incline.
    // The weapon algorithm applies its own half-angle in positive-up space.
    float slope = hero_ground_pitch();
    Aim aim = acquire(muzzle, dir, slope);
    if (aim.slot != preview.slot || id)
        LOG("preview t=%d lock=%d shot=%d ammo=%d\n", ticks, aim.slot, id, b.ammo);
    preview = aim;
    if (!id)
        return;
    muzzle_fx(muzzle, dir);
    Shot s = launch(id, HERO, muzzle, dir, slope, aim);
    if (id == 1)
        INFO("First Blaster shot. Item %d, ammo %d", HAND, b.ammo);
    LOG("launch t=%d id=%d hand=%d ammo=%d pos=%.6f,%.6f,%.6f yaw=%.7f pitch=%.7f lock=%d "
        "goal=%.5f,%.5f,%.5f\n",
        ticks, id, HAND, b.ammo, muzzle.x, muzzle.y, muzzle.z, s.dir.yaw, s.dir.pitch, aim.slot,
        s.goal.x, s.goal.y, s.goal.z);
    // Approximate the separate immediate sphere with GC target bounds.
    // Require an unobstructed centre and avoid a second hit on that enemy.
    V center = muzzle;
    center.z = origin.z + .5f;
    V from = origin;
    from.z = center.z;
    for (int i = 0; i < n; i++) {
        unsigned m = enemy(i), h = m ? info(m) : 0;
        if (!h || !(H(m + 52) & 0x1000))
            continue;
        float rad = B(h + 10) * .125f;
        if (rad > 3 || length(minus(point(m), center)) > .42f + rad)
            continue;
        unsigned obstacle = line(from, point(m), 0, HERO);
        if (!obstacle || obstacle == m) {
            deliver(&s, m, 1);
            s.near_hit = m;
            break;
        }
    }
    origin.z = muzzle.z;
    if (line(origin, muzzle, 0, HERO)) {
        LOG("blocked t=%d id=%d\n", ticks, id);
        return;
    }
    shots[id % COUNT] = s;
}
