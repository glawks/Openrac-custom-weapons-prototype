// SPDX-License-Identifier: GPL-3.0-or-later
// The simulation reads the current guest hand. Rendering can advance one
// pose before draw. Bind first-frame visuals to the matching render anchor.
typedef struct {
    int part, joint;
    float scale;
    const V *keys;
    int count;
} Socket;
static Socket muzzle = {0, 56, 7.f / 48, barrel, 30};
static const Socket *bound;

static void (*joint_world)(unsigned, int, unsigned);
static float grip[16];
static V local_key(void) {
    return bound->keys[socket_key % bound->count];
}
static V socket_point(void) {
    return placed_point(grip, local_key());
}
static void read_grip(const Socket *which) {
    bound = which;
    openrac_gaddr save;
    unsigned tmp = api->stack_push(64, &save);
    joint_world(HERO, which->part, tmp);
    for (int j = 0; j < 16; j++)
        grip[j] = F(tmp + 4 * j);
    api->stack_pop(save);
    for (int j = 0; j < 12; j++)
        grip[j] *= which->scale;
    grip[15] = 1;
}
// Convert the billboard's world axes into hand space. The socket translation
// is in the unscaled GLB's coordinates. The next prop_pose detaches it.
static int attach_socket(int h) {
    float axes[16], offset[16] = {0};
    if (h < 0 || api->prop_frame(self, h, axes))
        return -1;
    for (int c = 0; c < 3; c++)
        for (int r = 0; r < 3; r++)
            for (int k = 0; k < 3; k++)
                offset[4 * c + r] += axes[4 * c + k] * grip[4 * r + k] / bound->scale;
    V p = scale(local_key(), bound->scale);
    offset[12] = p.x;
    offset[13] = p.y;
    offset[14] = p.z;
    offset[15] = 1;
    if (api->prop_attach(self, h, slot(HERO), bound->joint, 0, offset)) {
        LOG("socket_error t=%d h=%d\n", ticks, h);
        return -1;
    }
    return h;
}
