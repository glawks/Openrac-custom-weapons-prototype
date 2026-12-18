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

## 5a probe results (NTSC-U, 18 Dec)

- The Weapons and editor grid is at relocated 0x259F58 (0x28CB38 in this run). It holds 24 cells of 10 bytes, followed by 0xFFFF at +246. **Each cell carries its own icon**: u32 at +0 (0xEA64 = 60004, the Lancer icon), with the item id as u16 at +6. The 24 ids are fixed, in the order of `kStock`. Item 33 is not among them, so custom weapons never show. Risk 1 is solved: page 2 can give each id-33 cell its own icon.
- The grid is 4 columns by 6 rows, so the index is x + 4·y. The Weapons cursor is at inv +0x4FC (x) and +0x500 (y). The editor cursor is at ed +0x814 (x) and +0x818 (y), ed +0x820 is the item under it, and ed +0x7CC is the ring slot (L1/R1 move it, Cross assigns and moves on).
- L2 and R2 do nothing on either screen natively. The editor's changes reach the quick select slots only when the editor closes. A Cross equip on the Weapons screen changes nothing until play resumes.
- The screen's pause page is 0x28C920 (Weapons) and 0x28CC38 (editor), which are the relocated 0x259D40 and 0x25A058.

## 5b (openrac-weapons 0.15.0)

`src/menu_pages.hpp`, written anew. On the Weapons screen, R2 writes page 2, but only over the stock grid exactly as the probe saw it. Page 2 has one cell per owned custom weapon, each id 33 with `icon_of` the weapon. L2, or leaving the screen, writes the 24 stock cells back byte for byte. Cross on a custom cell is kept from the game. That weapon goes in hand through `request_hand` as soon as play resumes.

Test: Pause, Weapons, R2. You should see three cells with the Lancer, Gravity Bomb and Blaster icons. Move over them, Cross the Blaster, and resume: the Blaster comes out. Then check that L2 brings the stock page back, and that leaving the screen on page 2 does too. Look for `weapons page 2: ...`, `... picked` and `weapons page 2 pick: ... ok`.

Open for 5b: the name and description shown for a custom cell are the bound weapon's row's text. The editor (5c) is not changed yet.

## 5b run 1 (0.15.0, 18 Dec): pages switch, but every icon is the bound weapon's

- R2/L2 work, and Cross on the Blaster put it in hand after resuming. There is no on-screen hint or page number.
- **All three cells showed the bound weapon's icon.** The decomp's `item_grid_menu_draw` (src/game/003478F0-grid-g8.c) draws each cell from `owned[id]` and `table[record_of[id]].icon`, so the cell's own first field is not used for drawing. Every id-33 cell draws row 33. Risk 1 is not solved by the cell. Options are in the thread (display ids or an overlay).
- After the pick, the game set the wheel's closed selection to the first slot of 33 (−1 → 3), and the framework switched to test-a. **0.15.1**: a selection change now only counts when the wheel's close stamp (relocated 0x1B18F8) moves within 10 ticks. Otherwise it is logged as `not from the wheel: ignored`.

## 5b with overlay icons (0.16.0, user chose the overlay, 18 Dec)

- Page 2's cells are now id 0, which the game draws as empty boxes. The framework draws each weapon's icon over its cell with `overlay.image`, in a callback that runs over menus (`on_overlay_phases(MENU)`).
- The icon pixels come from the game's own icon tables, the same ones RACRL's `icons.h` adds to (relocated 0x1B1888: element keys → pair → picture and colour table). The icon is 32×32 at 8 bits a texel (format 0x05050000), with the GS colour-table order and alpha 0x80 meaning opaque. It is made once per key into an overlay picture. Any other format is logged (`icon N not made: ...`) and drawn as nothing.
- Placement: a cell is at the panel position (`*(float**)(inv+0x498)`) + offset + (53.5·col, 47·row). The spacing comes from `item_grid_menu_draw`, but the offset constants are not in the decomp's source. They are the live settings `page_icon_x` / `page_icon_y` / `page_icon_size` (section "Weapons menu pages"). The first open also logs `weapons screen: panel at ..., icon widget ...` so the defaults can be fixed.
- A hint is drawn on the Weapons screen ("Page 1/2 > R2" or "L2 < Page 2/2"), and on page 2 the highlighted weapon's name is shown near the bottom.

## 0.16.0 run: nothing drawn (18 Dec)

- The icons were made (`icon 60004 / 60005 / 61515 made into overlay picture 4 / 5 / 6`), and the buttons and picks all worked, but nothing was drawn, not even the hint. The cause: a mod has **one** overlay callback (`on_overlay_phases` replaces `on_overlay`), so the later `on_overlay` for the HUD replaced the menu callback. **0.16.1** registers one callback for PLAYING and MENU and dispatches on `overlay->phase`.
- The 0.16.0 dump was taken on the first frame of the screen (panel 250, 207; widget 254, 223), before the grid had been drawn. 0.16.1 instead measures when R2 is pressed. `item_grid_menu_draw` leaves the icon widget at the last owned cell it drew, so base = widget − panel − (53.5·col, 47·row). It logs `weapons grid measured: ...`. The settings are now a nudge on top of that (default 16, 16: half an icon, if the widget's position is the icon's corner).

## 0.16.1 run: drawn, but in the wrong place (18 Dec)

- The overlay draws now: the hint, the name and all three icons. But the icons were in a row near the middle right of the screen. The "measure" read the icon widget's position as (254, 223) at every open, which is a stale value and not the cell's.
- From the screenshot (2560×1440): the overlay is 5 px a unit across and 3.21 px down. The icons came out exactly 53.5 units apart, so the overlay maths is right. The cells themselves, though, are 40 units apart across and 50.7 down on screen, and the first cell's centre is at about (101.4, 79.3). That is panel (250, 207) + (−148.6, −127.7).
- **0.16.2** uses those numbers. The nudge settings now default to 0, and the size to 28.

### 0.16.3 (18 Dec): page 2 polish

User feedback on 0.16.2: icons line up, but no glow on the selected cell, no sound on select, no ammo,
and the name sat lower than the game's own weapon names.

- Glow: the highlighted cell gets three faint warm layers behind it that breathe, and its icon grows
  a little; the other icons are drawn slightly dimmer.
- Ammo: a bar under each cell (cell centre + (-11.6, +20), 23.2 x 3.5, cyan fill by ammo/max) and
  "Ammo: a/b" for the highlighted weapon at panel + (84, 151), measured from the screenshots.
- Name: moved from the bottom box to where the game writes its weapon's name, panel + (48, 188),
  no box. Settings page_text_x / page_text_y nudge name and ammo together.
- Sound: the SDK's ui_sound plays only on a mod's own pages, and nothing plays the game's menu sounds
  on its Weapons screen. The framework writes a short blip (plugins/openrac-weapons/sounds/pick.wav)
  the first time and plays it with sound_play on a page-2 Cross pick. Cursor moves keep the game's
  own sound (the native cursor still moves).

### 0.16.4 (18 Dec): highlight like the game's

The 0.16.3 glow was wrong: the game does not glow or pulse the chosen cell, it draws that cell's
octagon outline bright light blue. Also found from the 0.16.3 screenshot: the SDK's `o->image` is
centred on (x, y) and its sizes are in units down, while `o->rect` is top-left in units across and
down, so the 0.16.3 glow and ammo bars sat down and right of the icons.

- The pulse, glow and dimming are gone. The chosen cell gets a bright outline picture (64x52, made
  once with overlay_image_create) drawn over the cell: centre icon + (1, 4), 57.6 x 46.7 units.
- The ammo bar is now inside the cell's bottom slot: centre icon + (4.2, 22.7), 29.4 x 4.5.

### 0.16.5 (18 Dec): outline = equipped, bar = XP

User: the bright outline marks the weapon that is equipped (chosen with Cross), not the cursor; and
the bar in each cell's bottom slot is the weapon's XP, not ammo.

- The outline now goes on the cell of the weapon in hand (backend.in_hand()), or the one just picked
  on page 2 before play resumes.
- The bottom-slot bar shows progress to the next level (Registry::level_progress); empty at the top
  level or with no XP yet. Ammo stays as the "Ammo: a/b" text for the highlighted weapon.
- 0.16.6: XP bar sized to the game's slot (115 px of 2560 = 23 units wide, centred under the icon).
- 0.16.7: XP slot drawn black with the progress fill (black only at max level, like the game's maxed Lancer); bar 23 x 4.6 centred under the icon at +22.4; highlight outline thicker (4 texels) with smaller corner cut (9), closer to the game's.
- 0.16.8: highlight outline also fills the bottom band round the XP slot (11 texels), and the equipped weapon's icon is tinted teal (0xB4FFF0), as the game lights its whole cell.
- 0.16.9 (user: bar is XP, empty at none, fills blue to max; extra levels need extra colours): level 1 fills blue over black; each later level fills in its own colour (green, yellow, orange, red, purple, pink, white) over the previous level's full bar; at the top level the bar is full in the colour that filled it.
- 0.16.10: the game's own menu sounds instead of the made-up blip. The Weapons screen plays snd_play_from_global_bank(n, 0, 0) (decomp 00345358-pad-g8.c: 3 cursor, 4 chosen, 5 refused), func_002E5E58 on NTSC-U v1.01, called by name with mod.function() as glawks/Vendor-Buy-All does for the vendor's sound. Page 2 plays 4 on a pick and 5 on Cross over an empty cell. (The SDK's ui_sound is RaC1-only in the port: rac2 has no menu_cue.)
- 0.16.11: the highlight's hole is an octagon too (inset 4, bottom raised 11 above the XP band, corners cut 8), so the inner corners are angled like the game's instead of square.

## 5c: Quick Select editor page 2 (openrac-weapons 0.21.0, 18 Dec)

Approved 18 Dec ("Build it as planned").

- The editor shows the same 24-cell grid as the Weapons screen (relocated 0x259F58), so page 2 reuses the same code. The editor is the pause page relocated 0x25A058; ed = arena + 0x3A388. Its cursor is ed +0x814 (x) and +0x818 (y), and only while ed +0x81C is 0 (1 is the small gadget grid, which is left alone). Its panel is the Pair pointer at ed +0x80C (decomp `radial_menu_draw_info_left`).
- R2 shows page 2, L2 goes back, leaving the screen puts the stock grid back. L3/R3 are not touched (kept for ring pages later, the user's decision).
- While the editor is open, its ring is the wheel cache (`g_radial_menu_pages[0]`, 8 entries of 0x1C: icon +0, state +4, item +0x18). The game's `AddMenuItemToRing` refuses item 0 and an unowned item, so Cross on a custom cell is kept from the game. The framework calls `ProxyBackend::assign_quick`, which:
  - empties any other slot that held the same weapon (as the game moves an item already on the ring);
  - writes the ring entry (item 33, the weapon's icon, state 0) and the quick select slot, and records the weapon for the slot (`m_quick_weapon`);
  - binds the weapon's row first when nothing is bound, so 33 is owned and the ring draws it.
  It then plays the chosen sound (4) or refusal (5), and moves the ring slot (ed +0x7CC) on, wrapping after 7, as the game does.
- Square (clear) is the game's own. When play resumes, the framework sees the slot no longer holds 33 and forgets its weapon.
- New settings `editor_page_x/y` nudge the overlay on the editor's page, since its panel offset was not measured. The log prints "quick select editor: panel at x y" once.

### Test (NTSC-U)

1. Open the Quick Select editor and press R2. Check that the custom icons sit in the cells (if not, send a screenshot; `editor_page_x/y` move them).
2. Pick a ring slot with L1/R1, then press Cross on a custom weapon. You should hear the chosen sound, see its icon in the ring slot, and the ring slot should move on.
3. Put the same weapon in a second slot. It should leave the first slot.
4. Clear one custom slot with Square.
5. Close the menu. Open the wheel and check that the slots and icons match, then equip each custom weapon from the wheel.
6. Save, reload, and check the slots again.

### 5c run 1 (0.21.1, 18 Dec)

Cross on a custom weapon put it in the ring, one slot before the highlighted one. The game's `AddMenuItemToRing` writes entry (ed +0x7CC + 1) mod 8, not ed +0x7CC: the highlight is drawn one on from its index. 0.21.2 writes the same entry the game does. The icons and the name sit right after the 0.21.1 nudge.

### 5c result (0.21.2, 18 Dec): PASS on NTSC-U

Custom weapons go into the highlighted ring slot from the editor's page 2, and the user confirmed it works.

## Decision (18 Dec): wheel pages stay in EQS

The user decided that extra wheel (ring) pages are not copied into the framework. This replaces the earlier plan to copy EQS's page code. Players who want one wheel get the framework's 8 slots. Players who want more install EQS, which will read the custom weapons through an optional catalog service from the framework (Phase 6, on the EQS side). The framework still never depends on EQS. L3/R3 in the editor stay unused by the framework.
