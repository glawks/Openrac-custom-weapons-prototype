# Phase 3 plan: one shared proxy id (NTSC-U v1.01)

This is the plan for Phase 3, approved for NTSC-U only on 2026-12-16. Nothing in it is built yet; the build waits for the user's go-ahead.
It narrows Approach A in [02-proposal-next-stages.md](02-proposal-next-stages.md) using what the probe found ([04-probe-results.md](04-probe-results.md)).

## What the record's +0x0C field is

`Item_Equip` (`func_002AD860`, `src/game/002AD860.c`) reads `row[+0x0C]`, and the value decides which hero slot the item goes into:

| +0x0C | hero slot | examples |
|---|---|---|
| 0 | the hand (`g_slot_index_first`) | wrench, Bomb Glove, Lancer, Gravity Bomb |
| 1 | the second slot (boots) | 35, 52 |
| 2 | the third slot (helmet) | 47, 48 |
| 3 | the fourth slot | 1 |

Before an item in state 0 is equipped, `Item_Equip` also loads the row's class (`+0x14`) into a free class cache slot if it isn't already there.
It refuses to do this while a sequence (cutscene) is active.
So a row's presentation class is loaded at equip time, not only when the level loads. That lowers risk 2 from the proposal, although it still has to be tested.

## The proxy id: 33

Of the ids the probe cleared, only 11, 33 and 40 have a hand row (+0x0C = 0).

- **33 (chosen).** No code references it. Its row has no icon and no text, and it never changed across 7 levels. Its class (2076) is next to the thrown weapon 34's (2078).
- **40 (fallback).** Its icon is 0xEA7E, which EQS hides. Its class (2653) also appears in boots data (row 52, +0x08), which is a small worry.
- **11 (last resort).** It has a cut weapon's template data, and row 119 links to it.

1 and 35 aren't hand items, so they are out. The backend only turns on when `find_disc` returns `ntsc`. On PAL or v2.00 it logs "not verified on this disc" and does nothing.

## How it works

All of this is in `src/backend/rac2/`. The core registry is unchanged.

1. **Row.** After each level load (rows are reloaded with every level program), the backend copies the current presentation row (30 Lancer, or 42 Gravity Bomb) into row 33.
   - It keeps +0x0C = 0. The icon and text come from the presentation.
   - No vanilla row is written.
2. **Ownership and ammo.** owned[33] = 1 only while a custom weapon is bound. ammo[33] mirrors the active custom weapon's ammo in the registry.
   - The backend never calls `Item_Give(33)`, so 33 never enters the inventory order list or the quick select.
3. **Switching (Approach A).**
   - To change which custom weapon is bound: `Item_Equip(10)`, then wait until the hand is 10.
   - Then copy the new presentation row into 33 and write its ammo.
   - Then `Item_Equip(33)`, and confirm the hand is 33 and the held moby's class matches the presentation.
   - Each step has a timeout of about 1 s and is logged. On timeout it falls back to the wrench and marks nothing as active.
   - `Item_Equip` is called through the `original` pointer of the mod's own `rac2.item.equip` hook, from `on_frame`.
4. **Firing.** The `rac2.weapon.take_ammo` hook calls `registry.fire()` when the hand is 33 and writes the remaining ammo back.
   - The `on_pad` hook masks the fire button while the active weapon is cooling down or out of ammo.
5. **Experience.** The `rac2.weapon.level_up` hook blocks the step for 33, so the proxy never upgrades.
6. **Save.** The `rac2.save.serialize` hook clears owned[33] and ammo[33] while the save is written, then restores them.
   - Custom weapon state goes in the mod's own save sidecar (`save_data_set`), using the registry's save and load.
7. **Vendor.** The `rac2.vendor.build_list` hook drops any row for 33, in case one appears.

## Open risks and how each is tested (all on NTSC-U)

| # | Risk | Test |
|---|---|---|
| 1 | `Item_Equip` called from `on_frame` through the hook's original may not be safe outside the game's own call sites | Call it from a hotkey, and log hand, held moby and the return value each tick |
| 2 | The held moby keeps the old class after a row swap | Switch between a Lancer and a Gravity Bomb presentation 20 times; check the class at +0x1220 |
| 3 | The HUD icon or ammo is cached at equip time | Watch the HUD after each switch, after a death and after a level change |
| 4 | Kills credit XP to the Lancer instead of 33 | Read xp[30] and xp[33] before and after kills with the proxy |
| 5 | owned[33] shows up in collection progress, the weapon menu or a vendor | Open the menus and a vendor with the proxy bound |
| 6 | The save keeps 33 | Save, then check owned[33] and ammo[33] in the file with the save editor; load and confirm the weapon comes back from the sidecar |
| 7 | Death or a level change leaves 33 in hand with a stale row | Die and change levels with the proxy in hand |

If 1 or 2 fails, Approach A stops there. The fallback (B, one id per weapon using 33 and 40) then goes back to the user for a decision; it won't be switched to silently.

## Scope

Phase 3 delivers the backend plus a debug hotkey to bind custom weapons A and B, and logs. The two dummy weapons are Phase 4, and a test UI is Phase 5.
