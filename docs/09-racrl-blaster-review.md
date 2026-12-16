# Review: RACRL "Expanded Arsenal - Blaster Dev" 0.5.5

Read-only review of the RaC1 Blaster port the user received (16 Dec 2026), to see what the
framework would need to host a ported RaC1 weapon. **No code from it is in this repository**
(see "License"). Nothing was built or run.

## What it is

- A C plugin DLL (one translation unit, about 2,600 lines in 22 headers and one .c file), Windows x64 only,
  SDK API 1.42, **NTSC-U v1.01 only**, active only on **Oozla and Barlow** (levels 1 and 4).
- It reads the player's own prepared RaC1 US data at run time (`reads_games: rac1`) and caches
  the RaC1 Blaster's model (RaC1 class 168, as a .glb), its textures and four sound cues in the
  installed mod's folder. It ships no game data.
- Its README calls it a single-weapon test with a "registration handoff": every workaround is
  listed with the host call it expects to be replaced by. That maps closely onto this framework.

## How it works

| Area | What it does | Compared with this prototype |
|---|---|---|
| Item id | Borrows **item 15** and fills its 224-byte row itself (text ids, icon, price, ammo, hand settings copied from the Gravity Bomb row, class 3299). Checks the row is still the disc's empty one before binding. | We borrow 33. **Our Phase 1 ruled 15 out**: the hero's equipped-item input runs the glove-throw case for 15, and crates of kind 4 drop ammo for 15 ([01-borrowed-id-safety.md](01-borrowed-id-safety.md)). It sidesteps the first by suspending the held moby's update and masking Circle; the crate ammo would land on the Blaster. Not probed. |
| Model | Hides the held Gravity Bomb moby (`moby_visuals`, `moby_hide`), creates a **prop** from the cached .glb (`prop_create`) and attaches it to the hero's grip joint 56 (`prop_attach`), animating its clips by hand (`prop_animate`). | New to us. This is the piece that lets a custom weapon have a model that isn't a stock weapon. All SDK calls, no addresses. |
| Firing | Suspends the held moby's update, masks Circle, blocks the native ammo spend, and runs its **own shot simulation** (RaC1's Blaster logic re-written: rate, homing, travel) plus particles and sounds. | We let the stock weapon's code fire. Theirs is a fully custom weapon; ours reskins stock behaviour. |
| Damage | Each hit is posted with `moby_hit` from an invisible spawned "sender" moby, and the hit receipt is tracked (`Moby_GetHitMessage`) so the later death credits the Blaster. | Same problem we solved with shot serials, solved one level lower. Their note matches our NTSC-U run 2 finding: a lethal hit can come many ticks before the death is recorded. |
| XP | Credits the native XP of item 15 at the recorded death. | Ours keeps XP in the mod. |
| UI | Its own quick select grid, three wheels, inventory page 2, icons, a vendor offer on Barlow. Says **not to run it with EQS**. | Phase 5/6 topics; we keep EQS separate. |
| Save | Removes item 15 from the inventory fields around the game's serializer, then restores them. "Best effort", not tested over a campaign. | Same idea as our save hook. Ours also writes the wrench into the hand slot (the 0.3.3 crash fix). |
| Hard-coded | NTSC-U addresses throughout (hand, arrays, quick select, level data). | We keep addresses per disc in `discs.hpp`. |

## Code quality

Careful and defensive for a dev sample: it checks row signatures and a digest of every other row
before and after binding, validates guest pointers, and logs a ledger. But it is one translation
unit with shared private state and include-order dependencies, NTSC-U only, two levels only, and
it touches a lot of raw memory. It is a good source of *techniques*, not a base to build on.

## License

The plugin is **GPL-3.0-or-later** and follows GPL v3 sources (the Lombyte RaC1 decomp's
`blaster.c`). This repository and openrac-weapons are MIT. Copying its code in would make the
result GPL. So: learn from its design, write our own code, and if we ever want to ship their
Blaster with the framework, it should stay a separate mod (theirs, GPL) that registers through
the framework's API. Get the author's agreement before redistributing anything of theirs.

## What the framework would need to host it

1. **A "prop" presentation** next to the stock looks: hide the held stock moby, attach a mod's
   .glb prop to the grip, play its clips. All SDK calls (props, moby visuals), so no new
   addresses. The stock look (e.g. Gravity Bomb 42) still provides the hand pose.
2. **Custom fire**: a weapon flag that blocks the stock fire (we already mask Circle and handle
   Weapon_TakeAmmo) and hands the trigger to the weapon's own callback each tick.
3. **Damage credit by handle**: a way for a custom shot to post a hit that the framework
   credits to its weapon (their sender + receipt technique, or an SDK call if one appears).
4. It would use **our id 33**, not 15. Their row-filling code would be replaced by our
   proxy backend.

## Suggested next step

Finish Phase 4 (PAL and v2.00 smoke tests). Then a small, separate stage (proposed "Phase 4b:
prop presentation") that only proves step 1 with a test prop and our proxy 33, before Phase 5.
Custom fire and damage (steps 2 and 3) would follow once that works.
