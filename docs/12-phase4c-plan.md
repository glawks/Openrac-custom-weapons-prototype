# Phase 4c plan: the Blaster's own fire

Status: **approved 16 Dec 2026** (start with the probe). Step 4c-1 passed (0.6.0, docs/13). Steps 4c-2 and 4c-3 built: openrac-weapons 0.7.0 and rac1-blaster 0.1.0 (docs/14). Sounds deferred.

Phase 4b passed on NTSC-U (docs/11). The Test Blaster has the RaC1 Blaster model, hides the
Lancer, and earns its own XP. However, it still fires the Lancer's shots, sound and damage.
Phase 4c gives it the RaC1 Blaster's own fire, and moves it out of the framework into a
separate GPL mod that registers through the framework, as decided in docs/09.

## Goals

1. When the Test Blaster is in hand, the stock Lancer never fires. The Blaster fires its own
   shots, at its own fire rate, with its own visuals and sounds, and spends its own ammo from
   the registry.
2. Its hits damage enemies the way the game's own hits do. Kills credit the Blaster's XP
   through the Phase 4 kill credit (no second XP path).
3. The Blaster lives in `mods/rac1-blaster` (GPL-3.0-or-later). It talks to openrac-weapons
   (MIT) only through a published **service**, which is the first real test of the
   framework's API for other mods (input to Phase 7).
4. The framework still never depends on the Blaster mod or on EQS. Without the Blaster mod
   installed, openrac-weapons behaves exactly as it does at 0.5.4.

## Design

### Framework side (openrac-weapons, MIT)

- **Custom fire flag** on `WeaponDef` (`fire = Stock | Custom`). With `Custom`:
  - the stock fire is blocked while the proxy is in hand (the existing `fire_blocked` /
    `on_pad` path);
  - each tick, the framework hands the trigger to the weapon's owner (held, pressed, ammo,
    cooldown ready).
- **Ammo**: a `spend(handle, n)` that goes through the registry's ammo, cooldown and level
  cap. The HUD and save already follow the registry.
- **Hits**: `post_hit(handle, victim_slot, damage, position, velocity)`. This sends
  `moby_hit` with **attacker = the hero's held moby** (the hidden Lancer). That reuses what
  run 3 found in the game's code: a hit records `moby_get_kind_slot(attacker)`, and for the
  held moby that is the item in hand, 33. The kill then lands on xp[33], and the Phase 4
  credit already gives that to the bound weapon. No spawned "sender" moby is needed (RACRL
  needs one because it borrows 15 with a suspended Gravity Bomb).
- **Service** `openrac-weapons.registry`, version 1: a C table of functions.
  - `register_weapon`: definition plus model.
  - `on_trigger` callback.
  - `spend`, `post_hit`, `state` (ammo, level, XP).
  - `muzzle`: grip joint 56's world frame, via `moby_joint_frame` on the hero.

  The table is versioned and checked by size. A mod finds it in `on_mods_loaded`, the same
  way EQS finds Weapon Wheel Pause. The registry stays in openrac-weapons; the service is
  only a door to it.
- The test weapons A and B stay as they are. **test-c moves out**: the model copy and the
  Blaster's numbers go to the new mod.

### Blaster side (mods/rac1-blaster, GPL-3.0-or-later)

- Registers "rac1-blaster/blaster" through the service. It uses the Lancer look (as now)
  for the hand pose, the RaC1 model as its prop, and the custom fire flag.
- **Shots are simulated by the mod.** Each tick, a shot moves from its last point to its
  next point. `collision_line` (level and mobys, hero ignored) finds what it hits on that
  segment. A moby hit goes to `post_hit`, and a wall hit ends the shot with an impact
  effect.
- **Aim**: along the hero's facing (`hero_pose`), with a small auto-aim toward the nearest
  enemy in a forward cone that is in line of sight (`moby_list` + `collision_line`), like
  RaC1's.
- **Numbers** (fire rate, speed, range, damage, auto-aim cone) come from the RaC1 Blaster's
  own code in the RaC1 decomp (GPL, which is why this mod is GPL). Damage is scaled to RaC2
  enemies' health and tunable in settings.
- **Visuals**: the shot drawn with the game's own particles (`particle_spawn_ex`, energy
  bolt and trail), plus a muzzle flash and an impact burst. The prop's fire clip plays
  through `prop_animate` if the .glb has one.
- **Sounds**: the RaC1 Blaster's fire cues, decoded at load from the player's own RaC1 data
  (`iso_data/rac1/...`, VAG ADPCM to .wav) into the mod's folder. Nothing is shipped, the
  same as the model. If they can't be found, it is silent and logs why.

## Steps (each tested before the next)

1. **4c-1 probe (small, in openrac-weapons 0.6.0-probe):** two menu rows.
   - "Hit nearest enemy" posts one `moby_hit` with the held moby as attacker, then logs
     whether the death credits xp[33] and the Blaster.
   - An optional `on_moby_hit` logger (off by default) records the Lancer's own hits (mask,
     damage, attacker) for comparison.

   This settles the two biggest risks below before anything else is built.
2. **4c-2 framework:** custom fire flag, `spend`, `post_hit`, `muzzle`, the service v1, host
   tests. Version 0.6.0.
3. **4c-3 Blaster mod:** registration, shots, damage, particles, sounds, settings. Version
   rac1-blaster 0.1.0.
4. **4c-4 in-game tests:** NTSC-U first (fire, hit, kill XP, ammo, switching, death,
   save/load), then PAL and v2.00 smoke tests.

## Risks and open questions

- **Hit credit through the held moby** (step 1 checks it). If the game does not take
  `moby_hit`'s attacker as the hit's source for `moby_get_kind_slot`, the fallback is to
  read the dying moby's damage record (+0x17) at Moby_RecordDeath and credit by our own hit
  log, as RACRL's receipts do.
- **Damage mask and amount.** RACRL posts mask 0x10000 (0x10001 for a contact hit), and the
  game's damage code looks for 0x10000 effects. The probe logs what the Lancer posts, so
  we copy the game rather than guess.
- **`on_moby_hit` is one mod's only.** If another mod of the user's (godmode?) holds it, the
  logger is refused. That is fine: it is only diagnostics, and the Blaster itself only
  posts hits.
- **No firing animation.** With stock fire blocked, Ratchet's Lancer recoil and firing pose
  don't play. The Blaster may look stiff when it fires. To check in 4c-4. Faking the pose is
  out of scope.
- **Aim feel.** The hero's facing plus auto-aim is simpler than the Lancer's own targeting.
  In strafe or first-person-like aim it may feel off. To tune in testing.
- **Particles** share the game's pool (`OPENRAC_HOOK_FULL` when full). Shots still hit; only
  their look is lost.
- **Sound extraction** depends on the player's RaC1 data layout. The offsets must be found
  in our own way, from the data, not copied from RACRL.
- **Service API shape** becomes a public promise once another mod uses it. v1 is marked
  experimental in its docs until Phase 7.
- **Licensing.** Only `mods/rac1-blaster` is GPL. The repo README gets a per-folder license
  note. No RACRL code is copied; RaC1 decomp numbers are used under its GPL.

## Out of scope

Vendor, quick select or EQS integration (Phases 5 and 6), Blaster upgrades and mods beyond its
three levels, multiplayer, and levels other than what the user tests on.
