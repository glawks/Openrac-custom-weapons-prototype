# Phase 3: what was built and how to test it in game

The mod is `mods/openrac-weapons` (id `openrac-weapons`, 0.3.1). It is built by `build.cmd` / `build.sh` as
`dist/openrac-weapons-0.3.1-<platform>.zip`.
It follows [05-phase3-plan.md](05-phase3-plan.md), with the changes listed below.

## What it does
- **Two test weapons registered in the core registry**
  - A: Lancer look (30), 120 rounds, 0.15 s between shots.
  - B: Gravity Bomb look (42), 12 rounds, 1 s between shots.
- **Showing a weapon.** Either weapon is shown through item id 33. Its row is copied from the look's row with these changes:
  - `+0x00` (active) is left at 0.
  - The version links are cleared.
  - The ammo capacity is set to the weapon's own.
- **Switching while 33 is in hand.** The mod puts the wrench (10) in hand first, then 33 again.
- **Ammo and cooldown.** Ammo is the registry's, per weapon, written into `ammo[33]` every tick.
  - Shots are charged through the `Weapon_TakeAmmo` hook.
  - While the weapon is cooling down or out of ammo, Circle (fire) is held up in `on_pad`.
- **Level-ups.** Blocked for 33. The xp of 33 is kept at 0.
- **Saving.**
  - The game's save never contains 33: the `Save_Serialize` hook clears it for the save and restores it afterwards.
  - Weapon state is stored in the mod's save sidecar.
- **After a level start or a death,** the weapon that was in hand is put back after 30 ticks.
- **Other discs.** On PAL and v2.00 it logs that the disc isn't verified and does nothing.

### Changes from the plan
- **No vendor hook.** The vendor's lists, the weapon menu and the challenge-mode inventory rebuild all skip rows whose `+0x00` is 0 (`shop_build_vendor_weapon_list`, `002CF340`). Leaving the proxy row inactive keeps it out of them without a hook.
- **A level start can't make a stale proxy.** For the same reason, a level start swaps an inactive item in hand for the wrench (`L00_002A3B88`). So a level load can't build the held weapon from the borrowed id's own row.
- **A `Level_Load` hook was added** so that a death, which reloads the same level, is noticed.

## Controls: the "Custom weapons" tab in OpenRAC's menu
| Row | Does |
|---|---|
| Put in hand: Test weapon A (Lancer look) | A in hand (given with full ammo the first time) |
| Put in hand: Test weapon B (Gravity Bomb look) | B in hand |
| Put in hand: Give the hand back (wrench) | wrench in hand, 33 unbound |
| Ammo: Refill both | both test weapons back to full |
| State: In hand / A ammo / B ammo | read-only: what is in hand and each weapon's own ammo |

The menu pauses the game, so a press is carried out as soon as the menu closes. The function keys and L3+R3 from the first build are gone, because the user's other mods already use them.
The "Give the test weapons when bound" setting can be turned off.

## Before testing
- **Use a throwaway save.** This mod writes to game memory for id 33.
- **Turn godmode's infinite ammo off,** because it would hide the ammo test. Noclip and godmode's other features are fine.
- **Leave EQS off.**
- **Turn the probe off.** It can stay on, but its log lines are noisy, since 33 is one of the ids it watches.

## Test steps (the risks in 05-phase3-plan.md)
1. **Equip (risk 1).** Load a save on any planet, open OpenRAC's menu, Custom weapons, Test weapon A, and close the menu.
   - The Lancer appears in hand with 120 on the HUD.
   - Log: `[orw] openrac-weapons/test-a in hand (held class 1490 ...)`.
2. **Switching (risk 2).** Alternate Test weapon B and Test weapon A from the menu about ten times.
   - The model alternates between the Lancer and the Gravity Bomb, and each shows its own ammo.
   - Log: `held class` alternates 1490 / 3299.
3. **Ammo and cooldown.**
   - Hold fire with A. It fires about 6 times a second and the count drops by 1 each shot.
   - B throws once a second at most and drops by 1 each throw.
   - Switch between them: each weapon keeps its own count, and the menu's State rows match the HUD.
4. **XP (risk 4).** Kill a few enemies with A.
   - The log shows `xp[30] a -> b while 33 is in hand` if kills credit the real Lancer.
   - Note whether the real Lancer's level bar moves.
5. **Menus and vendor (risk 5).** With A in hand, open the weapon menu, the quick select and a vendor. 33 must not appear in any of them.
6. **Save (risk 6).** With A in hand, save, quit to the title screen and load the save.
   - A's ammo comes back (log: `custom weapon state loaded`).
   - In the save editor, item 33 is not owned.
7. **Death and level change (risk 7).**
   - With A in hand, die. After respawn the wrench comes out, then A comes back within about half a second.
   - Do the same with a ship flight to another planet.
8. **Release.** Choose Give the hand back. The wrench is in hand and 33 is unbound (log: `proxy 33 unbound`).

Send the full log as before. The lines to look at start with `[orw]`.

## Results

### Run 1 (2026-12-16, NTSC-U, Endako, godmode on)
| Step | Result |
|---|---|
| 1 Equip | **Pass.** `equip 33 -> 1`, and the hand reached 33 in 2 ticks with held class 1490 (Lancer) |
| 2 Switching | **Pass, 4 switches.** The wrench step works: the hand goes 33 -> 0 -> 33. The held class followed the row each time (1490 / 3299), so the game rebuilds the held weapon from the swapped row |
| 3 Ammo | **Pass so far.** A went 120 -> 112 and B 12 -> 11, and each kept its own count across switches. The cooldown limit isn't confirmed yet: no "shot while it could not fire" line appeared, and the fire rate wasn't reported |
| Release, refill | **Pass.** The wrench came back, 33 was unbound, and refill worked |
| 4 XP | **Pass (corrected).** At first this was read as a fail. The user then confirmed that the real Lancer gained no XP from A's kills on 0.3.0, and the log has no `xp[30]` line. Kills credit the id in hand (33), and the backend clears xp[33] every tick, so custom weapon XP is currently discarded |
| 5 Menus | **Pass.** 33 doesn't appear in the weapon menu. With 33 in hand, the menu marks the real Lancer as equipped, which the user judged correct |
| 6 save, 7 death/level, vendor | not run yet |

### Extra guard (0.3.1), added after the first reading
- Kept as a safety net, since it changes nothing when the real weapon gains no XP. While 33 is in hand, the backend snapshots the presentation weapon's XP and takes back any gain every tick.
- The `Weapon_LevelUp` hook blocks the presentation weapon's level-up while 33 is in hand, so the real weapon can't step up in the same tick before the gain is taken back.
- **Known gap:** a kill made after switching away by a shot already in flight (a thrown Gravity Bomb) still goes to the real weapon. Attributing those needs the shot-serial tracking planned for Phase 4.
- The XP is discarded for now. Giving custom weapons XP of their own is a Phase 4 question.

Note: in the middle of a switch the hand reads 0, not 10. That is the game's own empty state between items, and the backend treats any hand other than 33 as "left".
