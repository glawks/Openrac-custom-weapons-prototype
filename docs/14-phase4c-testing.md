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
