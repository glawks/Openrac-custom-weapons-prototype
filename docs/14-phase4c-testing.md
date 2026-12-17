# Phase 4c: testing the RaC1 Blaster's own fire (openrac-weapons 0.7.0, rac1-blaster 0.1.0)

The plan is in [12-phase4c-plan.md](12-phase4c-plan.md), and the probe that cleared its main risk
is in [13-phase4c-probe-testing.md](13-phase4c-probe-testing.md).

## What changed

- **openrac-weapons 0.7.0 (MIT)**
  - Offers the service `openrac-weapons/registry` v1
    ([include/openrac-weapons/service.h](../include/openrac-weapons/service.h)). Other mods
    can register a weapon, shoot (ammo and fire rate), post hits as the weapon in hand, read
    its model's frame, read its state, put it in hand, and move its model.
  - New weapon flag: custom fire. The look's fire button (Circle) is always held up while
    such a weapon is in hand, and the button goes to its mod's trigger each tick.
  - Registration now closes at the game's first tick, so mods that load after this one can
    register.
  - A model can come from any installed game's prepared data. It is copied to
    `models/<game>/...` in this mod's folder.
  - **The built-in Test Blaster (test-c) is gone.** The C rows of the Custom weapons tab now
    show "another mod's weapon" (the first one registered). test-c's saved state stays in
    the sidecar unused. The Blaster model settings moved to the Blaster mod. "Hide the held
    stock weapon by" stays here.
- **rac1-blaster 0.1.0 (GPL-3.0-or-later)**, a new separate mod that requires openrac-weapons
  0.7.0. See its [README](../mods/rac1-blaster/README.md).
  - Fires a bolt every 0.1 s while Circle is held (RaC1: every 6 frames).
  - Bolt speed 40 units/s, range 23 units, both from RaC1's code.
  - Auto-aims at the nearest enemy in sight within 20 units and 30° of Ratchet's facing.
  - Damage 0.35 a bolt at level 1, ×1.5 at level 2, ×2 at level 3. Tunable.
  - Bolts, the muzzle flash and impacts are drawn with the game's particles.
  - No sound yet: RaC1's cues would have to be decoded from your RaC1 data, so that is a
    later step.

## Install

Build as usual (build.cmd), then add **both** archives in the launcher: openrac-weapons 0.7.0
and the new rac1-blaster 0.1.0. The Blaster needs openrac-weapons to load first, and the
launcher orders them by the `requires` field.

## Steps (NTSC-U)

1. Start the game. The log should show:
   - `[orw] service openrac-weapons/registry v1: offered`
   - `[blaster] registered with openrac-weapons: ok`
   - `[orw] model of rac1-blaster/blaster: models/rac1/level_00/mobys/moby_168.glb from ...`
   - `[orw] registration closed: 3 weapons`
2. OpenRAC menu, tab **RaC1 Blaster**, **Put the Blaster in hand**. Expected: the Blaster
   model in hand, no Lancer, and the HUD showing "Blaster (RaC1)" with 200 ammo.
3. Hold Circle: bolts fly out about ten a second and the ammo goes down. The Lancer must not
   fire, and there are no Lancer rounds or sound. The log has a `[blaster] first shot` line.
4. Shoot an enemy:
   - It is hit and reacts (`[blaster] first hit`).
   - It dies after a few bolts.
   - `[orw] kill: xp[33] +N -> rac1-blaster/blaster` appears and the HUD's XP rises.
5. Face slightly away from an enemy within about 20 units: bolts should curve onto it
   (auto-aim). Bolts should end on walls.
6. Run out of ammo: firing stops. Then use Buy ammo in Custom weapons, or refill.
7. Switch to another weapon and back, die, save and load: the Blaster keeps its ammo and XP.
8. Tell me how it looks and feels: bolt colour and size, damage (too weak or too strong),
   whether Ratchet's pose looks wrong without the Lancer's firing animation, and the fire
   rate.

## Results

(none yet)

### Run 1: NTSC-U, 0.7.0 (17 Dec 2026)

- **Fail: the service was refused.** `service "registry" refused: a name of the form <its
  id>/<name> ... are needed`. The port wants the whole name, "openrac-weapons/registry", not the
  part after the mod's id (as mod.hpp's comment suggests). So the Blaster found no service and
  stayed off. **0.7.1** offers it under the whole name.

### Run 2: NTSC-U, openrac-weapons 0.7.1 + rac1-blaster 0.1.0 (17 Dec 2026)

- **Pass:** the service was offered, the Blaster registered, its model was copied (now under
  `models/rac1/...`), and it was put in hand from the RaC1 Blaster tab with its model and no
  Lancer. Circle fired: `first shot: from the model (...), straight ahead, damage 0.52`.
- **Fail: nothing could be seen or hit.** `particles refused (-1)` and `collision_line
  refused`. Going Commando's port does not offer either to mods; both are RaC1-only so far
  (port/game/rac2/host/play.c lists no `collision_line` and no `particle_spawn_ex`).
- Damage 0.52 at level 1 was a bug: the registry counts levels from 1, so level 1 got the
  level 2 multiplier.
- **rac1-blaster 0.2.0:**
  - Each bolt is a **prop**: a small glowing double cone the mod writes as `bolt.glb` into its
    own folder at load, drawn additive and yellow. Muzzle and impact flashes use the same mesh.
  - What a bolt meets is worked out by the mod: the **collision triangles** near each step
    (`collision_triangles`: the level's and the mobys' with collision), plus each live
    creature as a sphere (radius 0.8, centred 0.7 up). Auto-aim's line-of-sight check uses
    the same trace.
  - Level 1 damage is 0.35 again.

### Run 3: NTSC-U, openrac-weapons 0.7.1 + rac1-blaster 0.2.0 (17 Dec 2026)

- Bolts fire and are seen, but **it looks bad next to RACRL's Blaster** (user, with a
  screenshot). The bolts are flat yellow diamonds that start at the grip, not the barrel. The
  model has no opening or firing animation. RACRL's has the RaC1 opening animation, the bolt
  pattern, and bolts coming out of the gun.
- What RACRL does differently (techniques only, no code taken):
  - it plays the model's own clips with `prop_animate` (0 opening, about 0.9 s; 1 idle;
    4 firing, a 30-key loop, one clock per burst);
  - it starts bolts at the barrel's front rim (the model points down its -y axis);
  - it draws bolts as soft glowing sprites (a white disc fading at its rim, its own mesh),
    not solid meshes.
- **openrac-weapons 0.8.0:** service v1 gains `model_animate(weapon, clip, seconds, loop)`
  (appended; a mod checks `size`).
- **rac1-blaster 0.3.0** (requires openrac-weapons 0.8.0):
  - plays clip 0 when it comes into hand, then 1, and 4 while firing;
  - finds the muzzle in the copied model (the middle of the vertices nearest its lowest y) and
    starts bolts there through the model's drawn frame, with `muzzle_x/y/z` settings to adjust;
  - draws bolts as camera-facing glow sprites stretched along their path (its own `bolt.png`
    and quad, both generated at load), tinted orange-yellow, additive.
