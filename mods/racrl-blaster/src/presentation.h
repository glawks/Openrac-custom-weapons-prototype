// SPDX-License-Identifier: GPL-3.0-or-later
// Renderer adapter and instance ownership. No damage, inventory or aiming state.
static int prop = -1;
static unsigned generation, hidden, hidden_uid, attached_hero;
static int since, burst, last_shot, release_tick, animation_key;
static void presentation_load(unsigned load, int level, int phase) {
    if (load != generation) {
        generation = load;
        prop = -1;
        hidden = 0;
    }
    if (prop >= 0 || (level != 1 && level != 4) ||
        (phase != OPENRAC_PLAY_PLAYING && phase != OPENRAC_PLAY_SCENE &&
         phase != OPENRAC_PLAY_MENU))
        return;
    // Request this before the scene build, even if the Blaster isn't equipped yet.
    prop = api->prop_create(self, "local/mobys/moby_168.glb");
    if (prop >= 0) {
        api->prop_hide(self, prop, 1);
        LOG("mesh t=%d load=%d phase=%d prop=%d\n", ticks, load, phase, prop);
    } else if (ticks == 1)
        LOG("mesh_error phase=%d rc=%d\n", phase, prop);
}
static void restore(void) {
    release_hand();
    if (!hidden)
        return;
    if (slot(hidden) >= 0 && H(hidden + 178) == hidden_uid)
        api->moby_hide(self, slot(hidden), 0);
    api->prop_hide(self, prop, 1);
    int rc = api->moby_visuals(self, NULL, 0);
    LOG("restore t=%d slot=%d rc=%d\n", ticks, slot(hidden), rc);
    hidden = 0;
}
static void present(int on, int fired) {
    unsigned m = I(0x18b040);
    int live = slot(m) >= 0 && B(m + 32) < 128;
    int cls = live ? H(m + 170) : -1;
    if (!on || !live || prop < 0 || !binding_for(HAND) || cls != binding_for(HAND)->rig) {
        restore();
        return;
    }
    if (hidden != m || hidden_uid != H(m + 0xb2) || attached_hero != HERO) {
        restore();
        // Manifest scale. GC hero joint 56 is the grip, not a bone of the prop.
        const float s = 7.f / 48.f;
        float offset[16] = {s, 0, 0, 0, 0, s, 0, 0, 0, 0, s, 0, 0, 0, 0, 1};
        int rc = api->prop_attach(self, prop, slot(HERO), 56, 0, offset);
        if (rc) {
            LOG("attach_error t=%d rc=%d\n", ticks, rc);
            return;
        }
        openrac_moby_visual suppress = {m, -1, 0};
        int hide = api->moby_visuals(self, &suppress, 1);
        LOG("attach t=%d rc=%d hide=%d slot=%d uid=%d\n", ticks, rc, hide, slot(m), H(m + 0xb2));
        if (hide)
            return;
        hidden = m;
        hidden_uid = H(m + 0xb2);
        attached_hero = HERO;
        if (api->prop_hide(self, prop, 0)) {
            restore();
            return;
        }
        since = ticks;
        burst = last_shot = release_tick = -1;
    }
    isolate_hand(m);
    api->moby_hide(self, slot(m), 1);
    // One clip clock per burst. Refire is faster than one traversal of sequence 4.
    if (fired) {
        if (last_shot < 0 || ticks - last_shot > 6)
            burst = ticks;
        last_shot = ticks;
    }
    if (fired)
        release_tick = -1;
    if (!b.frames && last_shot >= 0 && release_tick < 0)
        release_tick = ticks;
    int age = ticks - since;
    // The exported sequence 0 closes its loop at zero scale. Take the
    // opening through its last extended key (0.90 s), then use idle.
    int clip = last_shot >= 0 ? ((release_tick < 0 || ticks - release_tick < 7) ? 4 : 1)
                              : (age < 54 ? 0 : 1);
    int key = clip == 4 ? (ticks - burst) % 30 : clip == 0 ? age + 1 : 0;
    animation_key = clip == 4 ? key : 0;
    float secs = key / 60.f;
    int rc = api->prop_animate(self, prop, clip, secs, 0);
    if (rc) {
        LOG("anim_error t=%d rc=%d\n", ticks, rc);
        restore();
        return;
    }
}
