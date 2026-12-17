// SPDX-License-Identifier: GPL-3.0-or-later
// Suppress only the live instance used for hand projection. Its class and
// equip data remain native. Release before asking the engine to switch.
static struct {
    unsigned object, uid, cls, update;
} lease;
static void release_hand(void) {
    unsigned m = lease.object;
    if (!m)
        return;
    if (slot(m) >= 0 && B(m + 32) < 128 && H(m + 170) == lease.cls && H(m + 178) == lease.uid &&
        I(m + 100) == 0)
        I(m + 100) = lease.update;
    LOG("resume_update t=%d slot=%d\n", ticks, slot(m));
    lease.object = 0;
}
static void isolate_hand(unsigned m) {
    if (lease.object != m || lease.cls != H(m + 170) || lease.uid != H(m + 178)) {
        release_hand();
        lease.object = m;
        lease.cls = H(m + 170);
        lease.uid = H(m + 178);
        lease.update = I(m + 100);
        LOG("suspend_update t=%d slot=%d cls=%d fn=%x\n", ticks, slot(m), lease.cls, lease.update);
    }
    if (I(m + 100)) {
        lease.update = I(m + 100);
        I(m + 100) = 0;
    }
}
// Port: RACRL's Weapon_TakeAmmo guard and Circle masking (isolate_button) are gone.
// openrac-weapons blocks the native spend and masks Circle for a custom-fire weapon,
// and passes the button state to framework.h's trigger callback.
static int wait_release;
