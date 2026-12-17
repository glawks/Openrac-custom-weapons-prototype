# 17. Phase 5 plan: custom weapon pages in quick select (draft)

Status: draft, 17 Dec 2026. Needs approval before each step is built.

Idea (user): do what Expanded Quick Select does, but for custom weapons. The
framework copies EQS's technique; it never depends on EQS or changes it.

## How it works

- EQS shows a page by writing native ids into the 8 quick select slots
  (0x1A73B8 on v1.01) and the HUD cache (0x255170); the game does the equip.
  The committed slot is read from 0x1B1900 (v1.01).
- A custom page puts proxy id 33 in each slot that holds a custom weapon. On
  commit, the framework reads which slot was chosen and binds that slot's
  weapon to 33 before it is in hand (as the menu's "Put in hand" does now).

## Steps (each one small, tested before the next)

1. **One slot.** Put 33 in one empty quick select slot for the first custom
   weapon. Picking it equips that weapon. Proves slot read + bind on commit.
2. **A full page.** A button (to choose; not L3+R3 or F-keys, which are taken)
   switches between the stock slots and a page of up to 8 custom weapons;
   leaving the wheel or the level puts the stock slots back.
3. **Icons.** Each slot shows its own weapon's icon (HUD cache per slot, or a
   small overlay over the wheel if the cache can't hold different icons for one id).
4. **More pages** when there are more than 8 custom weapons.

## Risks

- All slots hold the same id 33; the game may merge or reject duplicates.
- Icons come from id 33's single row (step 3).
- With EQS on, both mods would write the same slots: Phase 5 runs with EQS off;
  sharing is Phase 6.
- Addresses are v1.01; PAL and v2.00 need EQS's offsets for them.
