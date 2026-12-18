# 20. Can the Weapons screen and quick select draw each custom weapon natively?

Investigation only, 18 Dec 2026. No code changed. Source: rac2-decomp (pinned c1fb0816, NTSC-U
v1.01 names; every unit cited is a matched decompilation, so its statement order is the retail
order), the OpenRAC port's hook table (`port/game/rac2/script_binding.c`) and SDK 1.42.4
(`include/openrac/games/rac2.hpp`).

## 0. A correction first: four different drawers

The SDK's note on `Item_Colors` names `func_00337210` as "the weapons screen's grid". The
decompilation says otherwise:

| Screen | Function | Called from | Object |
|---|---|---|---|
| Pause **Weapons** screen grid (4 x 6) | `item_grid_menu_draw` **func_003478F0** | func_0029C1A8 | resident + 0x39590 (our `inv`) |
| Weapons screen cursor, name and ammo text | `UpdateItemGridMenu` func_00346C60 | menu update | same |
| **Quick Select editor**, left grid | `DrawItemGrid` func_00337210 | `radial_menu_draw_info_left` func_00340498 | resident + 0x3A388 (our `ed`) |
| Quick Select editor, ring of 8 | func_0033FB98 (an update, not a draw) | func_0029C... (0029BCC8.c:474) | resident + 0x3A388 |
| In-game **quick select** wheel | `UpdateItemStatusHud` func_0034CEA0 | HUD update | the HUD |

`DrawItemGrid` also draws the gadget/item pages (00344848.c, 00345358-g8.c), but those pass
meter = 0, so they never call `Item_Colors`.

Item colours everywhere are `shop_choose_item_colors` **func_00336F20**, which the port exposes as
hook `rac2.item.colors` (`Item_Colors`, `void(i32 item, u32 a, u32 b, u32 colour)`; the three are
game addresses of the caller's locals). Names everywhere are `GetLocalizedString` func_00288FB8 =
`Text_ById`. Those are the only two SDK hook points called inside these functions. The SDK hooks
only declared points (`mod.hook<Point>`); there is no hook by address.

## 1. Weapons screen grid: `item_grid_menu_draw` func_003478F0 (003478F0-grid-g8.c)

Loop: `for row 0..5, for col 0..3`; the cell is `idPtr` into the fixed table `ref_00347468_10`
(10-byte entries, id at +6; our relocated 0x259F58). The cell index is `row*4+col`, kept in
registers only. Per cell, in this order:

1. Backdrop widget (menu+0x3B4) colour and position from (col, row). Highlight widget
   (menu+0x98) colour reset. Meter (menu+0x1C8) and icon (menu+0x378) hidden.
2. `if (g_item_owned_flags[*idPtr])` (no row "exists" test here). Then:
3. **Icon**: `hud_set_widget_value_pair(menu+0x378, row[slot[id]].icon (+0x3C), 0)`: the icon is
   stored as a float in the widget, `*(float*)*(widget+0x34)`.
4. **Icon position**: `object_set_first_float4(menu+0x378, 53.5*col + c2 + panel.x, 47*row + c3 + panel.y)`
   (the first float4 is `**(float**)widget`).
5. If icon == 0xEA7E: grey, skip 6–8.
6. **XP**: `meter_set_max(meter, row +0x6C)`; `meter_set_value(meter, xp[id] >> 5)`
   (`g_help_entry_state` is the XP array). Meter position from (col, row).
7. **`Item_Colors(id, &a, &b, &colour)`**, then the meter's colours = a, b and the icon tint = colour.
8. If row +0x6C <= 0: meter full.
9. **Ammo**: `if (ammo[id] == 0 && row.ammo != 0)` backdrop red.
10. **Equipped**: `if (stub_empty_19(ref) == id)` (func_0026F7A0) highlight colour 0x80FFDE8D.
11. Highlight position, then **all four widgets are drawn**: backdrop, icon
    (`hud_draw_colored_quad_widget`), meter, highlight.

The same four widgets are reused for every cell, so drawing reads them at step 11.

**Name and ammo text** are not drawn here. `UpdateItemGridMenu` func_00346C60 does them for the
cell under the cursor (`menu+0x4FC` column, `+0x500` row), in this order:
`sprintf(name, GetLocalizedString(row.name))` then `ammo = ammo[id]`, `max = row.maxAmmo`
(00345358-shop-g8.c:126–139). It also does `if (row +0x04) owned[id] = 1`.

### What `Item_Colors` can do here

It runs after the icon, XP max and XP value were read (3, 6), but **before anything of the
cell is drawn** (11), and before the ammo (9) and equipped (10) tests. It does not get the cell, but:

- **The cell can be found without any state**: at that moment the icon widget's first float4
  holds (53.5*col + c2 + panel.x, 47*row + c3 + panel.y). menu_pages.hpp already measures c2/c3
  (`base_x/base_y`, 0.16.1), and panel = `*(float**)(menu+0x498)`. So col and row follow exactly.
  Because the order is fixed (row-major, only owned non-0xEA7E cells), a counter would work too.
- **Icon**: too late to change row 33, but not too late for the cell: write the weapon's icon
  into the widget (`*(float*)*(menu+0x378+0x34) = icon`); it is drawn at step 11.
- **Colours / tint**: through the hook's own out-arguments, per weapon (version colour).
- **XP bar**: too late for row 33 +0x6C and xp[33], but the meter widget can be set again: write
  max at meter+0x40 and call the game's `meter_set_value` (func_00336B98, `mod.function`) with
  the weapon's XP. Or the vendor trick: write row 33 +0x6C and xp[33] for the *next* 33 cell.
  Step 8 (max <= 0) runs after the hook and reads row 33 +0x6C, so row 33's must stay > 0.
- **Ammo red backdrop** (9): runs after the hook, so ammo[33] can be set per cell inside it.
- **Equipped highlight** (10): compares the game's held item with 33, so every 33 cell lights up
  when a custom weapon is held. Not fixable from `Item_Colors` (it runs before and the widget's
  colour is written after). Only by changing the cell table's id for that one cell during the
  hook and restoring it at the next call (fragile), or by a hook on func_0026F7A0 (not in the SDK).
- **Name / ammo text**: `Text_ById` fires for the cursor cell's name; the cursor is known
  (`+0x4FC/+0x500`), and ammo and max ammo are read *after* that call, so writing ammo[33] and
  row 33's max ammo there gives native "Ammo: x/y" for the weapon under the cursor.

Preconditions: page-2 cells hold id 33 (not 0 as now), owned[33] = 1 while the page is drawn,
row 33 icon != 0xEA7E. Row 33's "exists" (+0x00) is not tested by this drawer.

## 2. Quick Select editor grid: `DrawItemGrid` func_00337210 (00337210.c)

Same idea, different gates. The descriptor (a stack array) comes from
`radial_menu_draw_info_left`: cells = `g_menu_item_table_first`, meter = ed+0x260,
icon sprite = ed+0x7D0, label = ed+0x98. Per cell: icon from the row (or the cell's own icon if
`cell.type == 2`), position, equipped colour, the **name** (`GetLocalizedString(row.textId)`,
only for the selected id), then `if (meter && row.exists)` XP + **`Item_Colors`**, and at the
end `DRAW(sprite)`. Two differences matter:

- `Item_Colors` only runs when **row +0x00 (exists) is set**. Row 33 is kept inactive (so it
  stays out of the vendor and is swapped to the wrench at level start), so today it is never
  called for a 33 cell. Setting row 33 +0x00 only while the editor is open would be needed.
- `cell.type == 2` draws `cell.icon` straight from the cell, with no owned test: a native,
  per-cell icon with no hook at all (but no XP bar, name or highlight for that cell).

The selected cell is `grid->selectedItem` by **id**, so with several 33 cells, all draw the label.

## 3. Quick Select editor ring: func_0033FB98 (0033F030-menu-g8.c)

`for i in 0..7` over `g_radial_menu_pages->items[i]` (0x1C bytes: icon +0, item +0x18, our
"wheel cache"). Per slot: **icon from the cache entry itself** (already per slot, which is how
step 4 icons work), then **`Item_Colors(items[i].id)`**, tint, then XP: `if (row.exists)` and
`row +0x6C` and `xp[id]`, all read **after** the hook.

The slot is identifiable without state: just before the hook the game hides that slot's bar
(`object_set_flag_value(bar_i, 0)`, bars at resident+0x36F28 + i*0x48, flag float at
`*(widget+0x10)`), and every earlier bar was set back to 1. So the only bar at 0 is slot i.
Since XP is read after the hook, row 33 +0x6C / xp[33] (and +0x00 exists) can be written for
the slot inside the hook: per-slot colour **and** XP bar, natively.

## 4. In-game quick select: `UpdateItemStatusHud` func_0034CEA0 (0034CEA0-menu-g8.c)

Same as 3: the slot icon comes from the cache (per slot), then `Item_Colors(slots[i].item)`,
then XP from the row (`rec->present`, `+0x6C`, xp) read after the hook; the same bar widgets
(resident+0x36F28 + i*0x48) are hidden just before the hook. After the loop it calls
`Item_Colors(selected)` once more and then reads `ITEM(selected)->icon` for the big icon.
So: slot = the bar at 0 (none at 0 = the trailing "selected" call), per-slot colour and XP are
native, and the trailing call is a natural point to put row 33 back.

The hovered name uses `Text_ById(row 33 +0x48)` and we know the hovered slot (HUD element 3
+0x74), so it can return the slot's own name.

## 5. SDK and port

- Hook points that run inside these functions: `Item_Colors` (func_00336F20) and `Text_ById`
  (func_00288FB8). No hook point exists for func_003478F0, func_00337210, func_0033FB98,
  func_0034CEA0, `hud_set_widget_value_pair` (func_00336920), `meter_set_value`, or
  `stub_empty_19` (func_0026F7A0). The port adds a point only by declaring it.
- `mod.function<Fn>("func_...")` calls any game function, so the hook can call
  `meter_set_value` and friends.
- Not yet proven in game: that the port's `Item_Colors` hook fires from these four call sites
  (the SDK says it does for the quick select and "the weapons screen's grid"; we have never
  hooked it). A one-line logging probe settles it.

## 6. The five approaches

| | Approach | Verdict |
|---|---|---|
| A | `Item_Colors` finds the cell and substitutes | **Possible with existing hooks.** Weapons grid: cell from the icon widget's position; overwrite the icon widget, meter and tint (drawn later); ammo red via ammo[33]. Ring and HUD wheel: slot from the hidden bar; colour and XP natively. Editor grid needs row 33 "exists" while open. Gap: equipped highlight on the Weapons grid. |
| B | Hook the icon/item-data lookup | Icons are a plain struct read (`row[slot[id]].icon`), not a function: nothing to hook. `hud_set_widget_value_pair` is a function but has no hook point (would need a new port hook, and it gets no cell). Not needed given A. |
| C | Hook the per-cell draw before data is read | There is no per-cell function: the loop is inline in func_003478F0 / func_00337210. Needs a new hook point on the whole drawer (pre/post), which still has no per-cell callback. Not viable without a new SDK callback. |
| D | Track the iteration index from an earlier hook | Works as a counter (order is fixed), but stateless identification (widget position, hidden bar) is safer and needs no reset point. |
| E | Swap row 33 at another point | Same as the shop for anything read **after** the hook: XP on ring/wheel, ammo on the grid, name and ammo text via `Text_ById`. Not for the grid icon/XP (read before), but A's widget overwrite covers those. |

## 7. Conclusion

- **Confirmed possible with existing hooks (A + E), no SDK change**, subject to one probe that
  the hook fires from these call sites:
  - Weapons screen grid: per-cell icon, tint, XP bar, ammo-empty backdrop; name and "Ammo x/y"
    for the cursor cell via `Text_ById`.
  - Editor ring and in-game quick select: per-slot colour and XP bar (icons are already per slot).
  - Editor grid: same as the Weapons grid, **if** row 33 +0x00 is set while the editor is open
    (a new risk to test: anything else that reads "exists" during the pause menu).
- **Possible only with a new hook into an existing game function**: the Weapons grid's equipped
  highlight (step 10). A hook point on `stub_empty_19` func_0026F7A0, or the fragile cell-id
  swap, or keep that one detail on the overlay.
- **Needs a new SDK callback**: nothing else found.
- **Not viable without changing how items are represented**: nothing found; the 33-sharing
  is worked around in every drawer because each draws a cell's widgets after `Item_Colors`.

Smallest change: one `Item_Colors` hook in the framework that (1) recognises the caller by
which screen is open, (2) finds the cell or slot statelessly as above, and (3) rewrites that
cell's widgets or row 33's values that are read after it. Plus page-2 cells written as 33
instead of 0, and the existing `Text_ById` hook extended to the cursor cell. Missing before
building: the probe that `Item_Colors` fires in all four, and a check that drawing reads the
widget's icon float at step 11 (it must, since one widget serves every cell).

## 8. Probe: 0.32.0 (`colors_probe.hpp`, setting `colors_probe`, on by default)

Read-only. The hook runs the game's own `Item_Colors` first and leaves its colours as they are;
then it notes the call. The calls of one burst (one frame) become one log line, logged only when
it differs from the last line for the same menu:

`colors probe [<menu>] N calls: id <item> @<caller's colour local> [icon(dx,dy)=<icon> meter(dx,dy) max <n>] bars0 <mask>; ...`

- `<menu>`: `weapons`, `editor (+0x81C n)`, `vendor`, `mode 0` (playing) and so on.
- `@...`: the stack address of the caller's colour variable. Each call site has its own, so the
  editor grid and the editor ring show different addresses in the same line.
- `icon(...)`/`meter(...)` (Weapons and editor only): the grid widgets' places relative to the
  panel at the moment of the call, and the icon the widget holds then. A cell's own place here
  means the cell can be found from the hook.
- `bars0`: the ring/wheel bars hidden at the moment of the call (bit i = slot i). A single bit
  per call that walks 0..7 means the slot can be found from the hook.

Test (NTSC-U, with at least one custom weapon in the quick select):
1. Play a moment and open the quick select wheel (in-game wheel).
2. Pause, open Weapons (page 1, then page 2 with R2), move the cursor a little.
3. Open the Quick Select editor, move over the grid and the ring.
4. Send the log lines starting `colors probe`.

Remove: delete `colors_probe.hpp`, its include and its hook block in `main.cpp`, and the setting.

### Probe results (run 1, 18 Dec, NTSC-U)

The hook fires in all four menus.

| Menu | Calls per frame | Identifies the cell/slot | Repeated 33 seen |
|---|---|---|---|
| In-game wheel (`UpdateItemStatusHud`) | 8 slots (`bars0` 01, 02, ... 80: exactly one bar hidden per call) + 1 trailing call for the selected item (`bars0 00`, another stack address) | yes, by the hidden bar | yes: slots 3 and 4 both 33 (`bars0 08`, `10`) in mode 4 |
| Editor ring (func_0033FB98) | 8 slots, same pattern, no trailing call | yes, by the hidden bar | yes: slots 3 and 4 both 33 |
| Editor grid (`DrawItemGrid`) | one per owned cell with an XP meter (30, 42); none for 33 (row 33 "exists" is 0, cells id 0) | yes: icon at panel + (-209, -130), (-155.5, -130), 53.5 apart; meter 33 below | not yet (no 33 cells) |
| Weapons grid (func_003478F0) | one per owned cell (30, 42), not only the selected one | yes: icon at panel + (-216, -148), (-162.5, -148), 53.5 apart | not yet (page-2 cells are id 0) |

Notes:
- The stack address of the caller's colour local is not a caller id: it changes with the
  context (wheel at @e00fff68/@e00fffe8 while playing, @e00fff78 with the wheel open, @e00fffd8
  at the vendor; the Weapons grid also showed @e00fffd8). Use the open screen, then the bar
  pattern (ring/wheel) or the widget place (grids), instead.
- The in-game wheel's update also runs at the vendor; it does not run on the pause screens.
- In the editor the ring and grid run in the same frame. At a ring call the grid widgets still
  hold the last cell drawn, so a ring call is recognised by its single hidden bar, a grid call
  by `bars0 00` plus the screen.
- Read only: the trailing wheel call's `icon` value 60004/60005 are the stock icons (0xEA64/65).

Conclusion of the probe: ring and wheel can tell repeated 33 slots apart now. Both grids give
every call its own cell place, but they only call for 33 once the page-2 cells hold 33 (Weapons)
and row 33 is marked as existing while the editor is open (editor grid). Those two preconditions
are the remaining tests.

### Probe 2: 0.33.0 (setting `colors_probe_cells33`, off by default)

With it on, page 2 of the **Weapons screen only** writes its weapon cells as id 33 instead of 0
(empty cells stay 0; the editor is untouched). The game then draws those cells itself (row 33's
look, the bound weapon's icon, under the overlay's icons: expect it to look doubled) and should
call `Item_Colors` for each. Cross on them is still kept from the game by the page code. Needs a
custom weapon bound (owned[33] = 1), or the game skips 33 cells as unowned.

Test: turn the setting on, open Weapons, R2 to page 2, move the cursor over the custom cells,
send the `colors probe [weapons]` lines, then turn the setting off.

Expected: one call per custom cell, each `id 33` with its own `icon(dx,dy)` (53.5 across,
47 down).

### Probe 2 results (0.33.1, 18 Dec): PASS

With page 2 cells as 33 (test-a bound, test-b in the next cell):
`id 33 icon(-216,-148)=60004 meter(-215,-115) max 280; id 33 icon(-162.5,-148)=60004 meter(-162,-115) max 280`.
One call per custom cell, each at its own place (cells 0 and 1, 53.5 apart). Both hold row 33's
icon (60004, test-a's look) and XP max (280, row 30's): the values the hook must replace for
test-b's cell. Weapons grid: confirmed workable with the existing hook. Remaining unknown: the
editor grid with row 33 marked as existing.

### Probe 3: 0.34.0 (editor grid)

The same setting now also writes page 2 as 33 in the Quick Select editor, and while the editor
shows page 2 it sets row 33 +0x00 (exists) to 1, putting the old value back when page 2 closes
(L2, leaving the screen). Log: `colors probe: row 33 exists set (was 0)` / `put back to 0`.

Test: setting on, a custom weapon bound, open the Quick Select editor, R2 to page 2, move over
the custom cells, L2 back, leave the pause menu, play a moment (the held weapon and the wheel
should be as before), send the `colors probe` lines, setting off.

Expected: `colors probe [editor (+0x81C 0)]` with one `id 33` call per custom cell from the grid
(caller differs from the ring's 8 calls), each with its own `icon(dx,dy)`.

### Probe 3 results (0.34.0, 18 Dec): PASS

Editor page 2 as 33 with row 33 marked existing: the grid (`@e00fff48`) calls `Item_Colors`
once per custom cell, `id 33` at icon (-209,-130), (-155.5,-130), (-102,-130) (53.5 apart), next
to the ring's 8 slot calls (`@e00ffff8`, one hidden bar each, the custom slot 3 as `id 33 bars0 08`).
Row 33 went back to 0 on L2 and on leaving the screen; play went on normally afterwards (Blaster
fired, wheel as before). All four menus are confirmed: the cell or slot can be told apart in each.
