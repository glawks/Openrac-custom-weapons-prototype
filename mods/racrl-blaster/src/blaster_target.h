// SPDX-License-Identifier: GPL-3.0-or-later
// Launch-time cone and sightline policy for the RAC1 Blaster.
static Aim acquire(V pos, Angles dir, float slope) {
    Aim best = {.range = 20, .slot = -1, .probe = {dir.yaw, -dir.pitch}};
    for (int i = 0; i < n; i++) {
        unsigned m = enemy(i);
        if (!m || !(H(m + 52) & 0x1000) || !info(m))
            continue;
        unsigned t = info(m);
        Aim candidate;
        if (!consider(&best, pos, point(m), t ? B(t + 10) * .125f : 0, slope, slot(m), &candidate))
            continue;
        unsigned a = line(camera, candidate.point, 6, HERO),
                 z = line(pos, candidate.point, 6, HERO);
        if ((a && a != m) || (z && z != m)) {
            break;
        }
        best = candidate;
    }
    return best;
}
