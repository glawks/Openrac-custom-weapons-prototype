// SPDX-License-Identifier: GPL-3.0-or-later
// A pool of instances of one textured quad. Native depth test, no overlay fallback.
enum { POOL = 176 };
static int handle[POOL], capacity, used, shown;
static unsigned world_load;

static int attach_socket(int h);
static void allocate_world(unsigned load) {
    if (world_load == load && capacity)
        return;
    world_load = load;
    capacity = shown = used = 0;
    for (int i = 0; i < POOL; i++) {
        int id = api->prop_create(self, "local/falloff.glb");
        if (id < 0)
            break;
        handle[capacity++] = id;
    }
    LOG("pool_fx t=%d n=%d\n", ticks, capacity);
}
static V cross(V a, V b) {
    return (V){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static int soft(V p, float size, unsigned color, float alpha) {
    if (alpha <= 0)
        return -1;
    if (used >= capacity) {
        LOG("exhausted t=%d\n", ticks);
        return -1;
    }
    V z = unit(minus(camera, p)), x = unit(cross((V){0, 0, 1}, z)), y = cross(z, x);
    openrac_prop_pose pose = {.size = sizeof pose,
                              .flags = OPENRAC_PROP_MATRIX | OPENRAC_PROP_TINT,
                              .matrix = {x.x * size, x.y * size, x.z * size, 0, y.x * size,
                                         y.y * size, y.z * size, 0, z.x, z.y, z.z, 0, p.x, p.y, p.z,
                                         1},
                              .tint = {((color >> 16) & 255) / 255.f, ((color >> 8) & 255) / 255.f,
                                       (color & 255) / 255.f, limit(alpha, 1)},
                              .blend = OPENRAC_PROP_ADD};
    int h = handle[used++];
    if (api->prop_pose(self, h, &pose))
        LOG("pose_error t=%d h=%d\n", ticks, h);
    if (used > shown)
        api->prop_hide(self, h, 0);
    return h;
}
static void commit_world(void) {
    for (int j = used; j < shown; j++)
        api->prop_hide(self, handle[j], 1);
    shown = used;
    used = 0;
}
