# Phase 5 step 5: custom weapon pages in the Weapons menu (plan, 18 Dec 2026)

Goal: in the pause menu's Weapons screen, and in the Quick Select editor, a second page of the item grid lists the custom weapons, one cell each. The player can equip one from there, or put any of them in any quick select slot, like a stock weapon.

## What exists to build on

- **RACRL's `grid.h` / `pages.h`** (GPL-3, RACRL Blaster Dev 0.5.5) already do this for one custom item (id 15). The Weapons and editor item grid is 24 cells at relocated 0x259F58, 10 bytes a cell, with the item id as u16 at +6. R2/L2 swap the 24 ids for a page of custom ids and restore the stock grid afterwards. The cursor is `inv + 0x4FC/0x500` on the Weapons screen and `ed + 0x814/0x818/0x820` in the editor (arena = [0x1A8CFC], inv = arena + 0x39590, ed = arena + 0x3A388). The screen is told apart by the pause page pointer (0x259D40 Weapons, 0x25A058 editor). RACRL also draws the selected weapon's picture over the screen with an overlay image.
- **EQS** (MIT, glawks) has the wheel and editor *ring* pages (extra sets of 8 slots, L2/R2 in the editor, L1/R1 in play). The user decided that EQS's code is copied into the framework for those.
- The framework already keeps a weapon per quick select slot, follows the wheel, saves the slots and shows per-slot icons (steps 1 to 4).

## Proposed steps (each tested before the next)

1. **5a probe, read-only.** Log the 24 grid cells (all 10 bytes), the cursor fields and the screen pointer when the Weapons screen and the editor open, and when R2, Cross and the editor's assign are pressed. Nothing is written. This answers risks 1 and 2.
2. **5b Weapons screen page 2.** R2 shows one cell per owned custom weapon (each id 33). Cross on a cell binds that weapon, then equips it. L2 or leaving the screen restores the stock grid.
3. **5c editor page 2.** The same page in the Quick Select editor. Assigning a custom cell to a ring slot puts 33 there and records which weapon it is (`m_quick_weapon`), so steps 2a to 4 carry on as now.
4. **Later:** extra ring pages (EQS code), and more than 24 custom weapons (page 3+).

## Risks

1. **All cells are id 33.** The grid probably draws each cell's icon and name from the item row of its id. Every custom cell would then look like the bound weapon. Possible ways out, to be chosen after the probe: a per-cell icon field (if the 10-byte cell has one), rebinding row 33 to the cell under the cursor as it moves, or RACRL's overlay picture of the selected weapon.
2. **Which cell was picked.** The game only sees "33". The framework must read the cursor at the moment of Cross or assign. If the game acts on the press in the same tick, the framework has to bind the weapon one tick early, on cursor movement.
3. **License.** The framework core is MIT. RACRL's grid code is GPL-3 and is not copied into the core. The plan is a clean rewrite from the facts above (addresses, layouts), with the same approach. EQS code is MIT and can be copied.
4. **EQS side by side.** EQS also takes L2/R2 in the editor for its ring pages, and RACRL used L2/R2 for grid pages there. With both installed the buttons clash. The proposal is R2/L2 for the grid on the Weapons screen only, and in the editor only while EQS is not loaded. The framework still never depends on EQS. Full EQS coexistence is Phase 6.
5. **NTSC-U v1.01 only** at first. These are the addresses RACRL and EQS confirmed. PAL and v2.00 come later, using EQS's address profiles.
6. **Stock grid restore.** If the game saves or leaves the menu while page 2 is shown, the stock ids must be back first. RACRL restores on screen change and on close. The probe will log the close order.

## 5a probe (openrac-weapons 0.14.0, approved 18 Dec)

`src/menu_probe.hpp` only reads memory. Lines start with `[probe]`. NTSC-U v1.01 only.

Test, with the three custom weapons owned:
1. Pause, open **Weapons**. Move the cursor over a few cells, including the Lancer / custom weapon cell. Press R2, then L2. Press Cross on a stock weapon, then pause again.
2. Open the **Quick Select** editor. Move over the grid, press R2 and L2, assign a stock weapon to a slot with Cross, and clear one with Square.
3. Leave the menu and send the log.
