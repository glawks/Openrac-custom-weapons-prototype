# Phase 4 testing (openrac-weapons 0.4.0)

What 0.4.0 adds over 0.3.4 (plan: [07-phase4-plan.md](07-phase4-plan.md)):

- Each custom weapon has its own XP and levels, saved in the mod's sidecar (format 2). Kills
  made with a custom weapon no longer raise the real Lancer's, the real Gravity Bomb's or id 33's.
- A thrown bomb that kills after you switch away still counts for the weapon that threw it.
- Levels raise the ammo cap and fill the ammo. The Test Lobber changes its look at level 3.
- A small HUD at the bottom left while a custom weapon is in hand: name, ammo, level, XP bar.
- Menu rows to buy ammo with bolts and to jump a weapon to its next level.
- The test weapons are now "Test Rifle" (Lancer look) and "Test Lobber" (Gravity Bomb look).

Host tests: 255 registry checks and 150 backend checks pass (gcc and clang, -Wall -Wextra
-Wpedantic, ASan and UBSan).

## Install

Build with `build.cmd` (or `build.sh`), then add `dist/openrac-weapons-0.4.0-<platform>.zip` in
the launcher, replacing 0.3.4. The probe is not needed. A save made with 0.3.x loads: the weapons
keep their ammo and start at level 1 with 0 XP.

## Steps (NTSC-U first)

Keep the log open and send the lines with `[orw]` after each run.

1. **Rifle kills.** Put the Test Rifle in hand from the menu. Check the HUD shows at the bottom
   left. Kill a few enemies. Expected: log lines `kill: xp[33] +N -> openrac-weapons/test-a`, the
   HUD's XP bar fills, the menu's "Test Rifle level" row rises. The real Lancer's XP does not move
   (check it in the weapons menu or the save editor).
2. **Lobber kills.** Same with the Test Lobber. Expected: `shot <n> (item 42) is
   openrac-weapons/test-b's` when you throw, then `kill: xp[42] +N -> openrac-weapons/test-b`.
3. **Switch before it lands.** Throw a Lobber bomb at a group of enemies and switch to the wrench
   (or anything) before it lands. Expected: the kill still logs `-> openrac-weapons/test-b`.
4. **Real weapon.** Kill with the real Gravity Bomb and the real Lancer. Expected: `kill: xp[42]
   +N: the real weapon's`, and the real weapon gains XP and can level up as normal.
5. **Level-ups.** Use "Test Rifle: XP to the next level" (Experience section) with the Rifle in
   hand. Expected: "LEVEL UP" over the HUD, ammo cap 150 and full. Do the same twice for the
   Lobber: at level 3 the bomb in hand should change to the Gravity Bomb's last version, through
   a quick wrench switch. Tell me if anything looks wrong or the game complains about a class.
6. **Buy ammo.** Shoot some ammo off, then use "Buy ... ammo". Expected: bolts go down by the
   price per round, ammo fills up to the cap (or as far as your bolts go).
7. **Save and load.** Save, quit to the title, load. Expected: both weapons' levels and XP are
   back (menu rows), and the HUD shows again when one is in hand.
8. **Flight.** Fly to another planet with a custom weapon in hand. Expected: it comes back in hand
   as in 0.3.2, XP kept.

Then a short smoke test on PAL and v2.00: steps 1, 2, 5 and 7.

## Things to note for tuning

- The raw XP per kill in the `kill:` lines. The level thresholds (Rifle 3000 / 9000 / 20000,
  Lobber 2000 / 6000) are a guess in the game's raw units, and will be tuned from these numbers.
- Whether the HUD panel overlaps anything of the game's at your resolution.

## Results

None yet.
