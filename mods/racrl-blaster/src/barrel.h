// SPDX-License-Identifier: GPL-3.0-or-later
// Sample the 30 firing poses from the installed GLB. Called only after the
// class 168 layout check in prepare_assets. These are byte offsets, not poses.
// The original skin, clips and hierarchy go to OpenRAC unchanged.
typedef struct {
    double t[3], q[4], s[3];
} JointPose;

static int json_vec(const uint8_t *glb, int offset, double *v, int n) {
    const char *p = (const char *)glb + offset;
    for (int i = 0; i < n; i++) {
        char *endptr;
        v[i] = strtod(p, &endptr);
        if (endptr == p || *endptr != (i + 1 == n ? ']' : ','))
            return 0;
        p = endptr + 1;
    }
    return 1;
}
static void vec_key(const uint8_t *track, int j, double t, double *out) {
    float pair[6];
    memcpy(pair, track + 12 * j, sizeof pair);
    for (int i = 0; i < 3; i++)
        out[i] = (1 - t) * pair[i] + t * pair[3 + i];
}
static void rot_key(const uint8_t *track, int j, double t, double *out) {
    int16_t pair[8];
    double q[8], dot = 0, u = 1 - t, v = t;
    memcpy(pair, track + 8 * j, sizeof pair);
    for (int i = 0; i < 8; i++)
        q[i] = pair[i] == -32768 ? -1 : pair[i] / 32767.;
    for (int i = 0; i < 4; i++)
        dot += q[i] * q[i + 4];
    if (dot < 0) {
        for (int i = 4; i < 8; i++)
            q[i] = -q[i];
        dot = -dot;
    }
    if (dot < .99999) {
        double angle = acos(dot);
        u = sin(u * angle) / sin(angle);
        v = sin(v * angle) / sin(angle);
    }
    for (int i = 0; i < 4; i++)
        out[i] = u * q[i] + v * q[i + 4];
}
static void apply_joint(double *xyz, const JointPose *pose) {
    double x = xyz[0] * pose->s[0], y = xyz[1] * pose->s[1], z = xyz[2] * pose->s[2];
    double a = pose->q[0], b = pose->q[1], c = pose->q[2], d = pose->q[3];
    double h = 2 * (b * z - c * y), j = 2 * (c * x - a * z), k = 2 * (a * y - b * x);
    xyz[0] = x + d * h + b * k - c * j + pose->t[0];
    xyz[1] = y + d * j + c * h - a * k + pose->t[1];
    xyz[2] = z + d * k + a * j - b * h + pose->t[2];
}
static int sample_barrel(const uint8_t *glb) {
    // Bounding midpoint of the 24 vertices of the front rim, in bind space.
    double lo[3] = {100, 100, 100}, hi[3] = {-100, -100, -100};
    int count = 0;
    for (int i = 0; i < 923; i++) {
        float p[3];
        memcpy(p, glb + 19936 + 12 * i, 12);
        if (p[1] >= -4.30)
            continue;
        count++;
        for (int k = 0; k < 3; k++) {
            if (p[k] < lo[k])
                lo[k] = p[k];
            if (p[k] > hi[k])
                hi[k] = p[k];
        }
    }
    if (count != 24)
        return 0;
    float inv[16], time[16], root[3];
    memcpy(inv, glb + 97936 + 16 * 64, sizeof inv);
    memcpy(time, glb + 114084, sizeof time);
    memcpy(root, glb + 114152, sizeof root);
    double local[3];
    for (int k = 0; k < 3; k++) {
        local[k] = inv[12 + k];
        for (int j = 0; j < 3; j++)
            local[k] += inv[k + 4 * j] * (lo[j] + hi[j]) * .5;
    }
    // Node JSON offsets for translation, rotation, scale along 16 -> 0.
    static const int offsets[7][3] = {{2633, 2692, 2718}, {2501, 2542, 2568}, {2331, 2410, 2436},
                                      {2157, 2237, 2263}, {895, 952, 978},    {732, 805, 831},
                                      {161, 189, 215}};
    JointPose chain[7];
    for (int i = 0; i < 7; i++) {
        if (!json_vec(glb, offsets[i][0], chain[i].t, 3) ||
            !json_vec(glb, offsets[i][1], chain[i].q, 4) ||
            !json_vec(glb, offsets[i][2], chain[i].s, 3))
            return 0;
    }
    // Clip 4 animates nodes 0, 4 and 13 on this path.
    for (int i = 0; i < 3; i++)
        chain[6].t[i] = root[i];
    for (int tick = 0, j = 0; tick < 30; tick++) {
        double now = tick / 60.;
        while (j < 14 && now >= time[j + 1])
            j++;
        double t = (now - time[j]) / ((double)time[j + 1] - time[j]);
        vec_key(glb + 114560, j, t, chain[5].s);
        rot_key(glb + 117004, j, t, chain[3].q);
        vec_key(glb + 117132, j, t, chain[3].s);
        vec_key(glb + 117324, j, t, chain[3].t);
        double p[] = {local[0], local[1], local[2]};
        for (int i = 0; i < 7; i++)
            apply_joint(p, &chain[i]);
        barrel[tick] = (V){(float)p[0], (float)p[1], (float)p[2]};
    }
    return 1;
}
