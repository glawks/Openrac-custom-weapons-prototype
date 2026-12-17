// SPDX-License-Identifier: GPL-3.0-or-later
// Blaster sound events and original burst policy.
static void blaster_sounds(int on, int launch, int trigger_down, int ammo) {
    static int was, draw, dry, prev;
    if (!on) {
        stop_fire();
        was = dry = prev = 0;
        return;
    }
    static const float tail[] = {1,    .97f, .94f, .90f, .84f, .76f, .68f,
                                 .57f, .44f, .32f, .22f, .14f, .07f};
    drive_loop(&shot_loop, 1, launch, 6, .64f, trigger_down && ammo, tail, 13);
    if (!was) {
        draw = ticks;
        was = 1;
    }
    if (ticks == draw + 2)
        play_cue(2, .68f);
    if (ticks == draw + 29 && last_shot < 0)
        play_cue(3, .68f);

    if (dry)
        dry--;
    if (!launch && !ammo && trigger_down && (!prev || !dry)) {
        play_cue(0, .65f);
        dry = 25;
    }
    prev = trigger_down;
}
