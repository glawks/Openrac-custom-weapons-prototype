# 21. Plan: custom weapons drawn natively in the Weapons screen, editor and wheel

Based on docs/20 (all four menus call `Item_Colors` once per cell or slot, and each can be told
apart). Proposed 18 Dec 2026; build only after approval. NTSC-U v1.01 only, like the rest of the
menu work.

## What changes

One `Item_Colors` hook (replacing the probe) that runs the game's own colours first and then,
only when the call is for item 33, finds which custom weapon the cell or slot holds and fixes
the values the game is about to draw:

| Menu | How the weapon is found | What the hook sets |
|---|---|---|
| Weapons grid (func_003478F0) | screen = Weapons; cell from the icon widget's place (inv+0x378) relative to the panel; page-2 cell list | icon widget value (inv+0x378), XP bar (meter inv+0x1C8: max +0x40, value via the game's `meter_set_value` func_00336B98), tint and bar colours (the hook's out-values, from the weapon's look version), ammo[33] for the empty-ammo backdrop check |
| Editor grid (func_00337210) | screen = editor, bars all shown; cell from the sprite's place (ed+0x7D0) | same, on ed+0x7D0 / meter ed+0x260 |
| Editor ring (func_0033FB98) | the one bar hidden (resident+0x36F28+i*0x48); slot i -> the framework's quick-select slot weapon | colours; row 33 +0x6C (XP max) and xp[33] for that slot (read after the hook) |
| In-game wheel (func_0034CEA0) | same; the trailing call (no bar hidden) is the selected item | same; the trailing call puts row 33 and xp[33] back |

Page 2 cells are written as 33 (not 0) on both screens; in the editor row 33 is marked existing
while page 2 shows (as probe 3 did). The name and "Ammo x/y" under the cursor come from the
existing `Text_ById` hook plus ammo[33]/row 33 max ammo set for the cursor's weapon, so the game
prints them. Every value written to row 33, ammo[33] or xp[33] is put back before the next game
tick that could read it for the bound weapon (end of the menu frame, or the trailing wheel call).

The overlay code for icons, XP bars, names and ammo text on these pages is then turned off
(kept behind a setting until the native path has passed).

## Steps (each tested before the next)

1. Weapons grid: icon, tint, XP bar per cell. (Overlay icons off on page 2.)
2. Weapons screen name and ammo text for the cursor cell.
3. Editor grid: the same as 1, with row 33 existing while page 2 shows.
4. Ring and wheel: per-slot colour and XP bar; wheel name (already via Text_ById).

## Risks

- **Equipped highlight on the Weapons grid**: the game compares the held item with 33 after the
  hook, so every custom cell lights up while a custom weapon is held. Keep the overlay's own
  highlight for this one detail (or a later hook point on func_0026F7A0). Not fixable natively
  with the current SDK.
- **Restoring row 33 / ammo / XP**: values swapped for one cell must not leak into play or a
  save. The framework already pauses ammo sync for the vendor; the same guard is reused, and
  writes happen only while a pause screen or the wheel draws.
- **Row 33 existing in the editor**: probe 3 showed no side effect, but a save made while it is
  set would store it; the editor has no save option, and leaving restores it.
- **Cross on a 33 cell**: still kept from the game by the page code (unchanged).
- PAL and v2.00 need their own addresses later.
