// SPDX-License-Identifier: GPL-3.0-or-later
// Small mod-owned PCM bank. OpenRAC mixes all voices into the effects group.
static int sounds[4];
static void load_voices(void) {
    for (int k = 0; k < 4; k++) {
        char name[40];
        sprintf(name, "local/cue%d.wav", k);
        sounds[k] = api->sound_load(self, name);
        LOG("sample slot=%d handle=%d\n", k, sounds[k]);
    }
}
static void play_cue(int k, float gain) {
    unsigned voice = sounds[k] < 0 ? 0 : api->sound_play(self, sounds[k], gain, 1.f, 0);
    LOG("cue t=%d slot=%d gain=%.4f voice=%u\n", ticks, k, gain, voice);
}
// A loop is a burst, not an individual projectile. No detached tail on pause.
typedef struct {
    unsigned id;
    int last;
} LoopVoice;
static LoopVoice shot_loop;
static void stop_loop(LoopVoice *v) {
    if (!v->id)
        return;
    api->sound_stop(self, v->id);
    LOG("voice_end t=%d voice=%u\n", ticks, v->id);
    v->id = 0;
}
static void stop_fire(void) {
    stop_loop(&shot_loop);
}
static void drive_loop(LoopVoice *v, int slot, int serial, int interval, float gain, int sustain,
                       const float *release, int duration) {
    if (serial) {
        if (v->id && ticks - v->last > interval)
            stop_loop(v);
        if (!v->id) {
            v->id = api->sound_play(self, sounds[slot], gain, 1.f, 1);
            LOG("cue t=%d slot=%d gain=%.4f voice=%u\n", ticks, slot, gain, v->id);
        }
        v->last = ticks;
        LOG("pulse t=%d id=%d voice=%u\n", ticks, serial, v->id);
    }
    if (!v->id)
        return;
    int age = ticks - v->last;
    if (age >= duration) {
        stop_loop(v);
        return;
    }
    float volume = gain * (sustain && age < interval ? 1 : release[age]);
    int rc = api->sound_set(self, v->id, volume, 1.f);
    LOG("voice t=%d voice=%u age=%d gain=%.4f rc=%d\n", ticks, v->id, age, volume, rc);
}
#include "blaster_tone.h"
