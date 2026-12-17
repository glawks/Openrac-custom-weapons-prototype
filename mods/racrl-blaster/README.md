> **Ported to openrac-weapons (glawks, Dec 2026).** This is RACRL's mod, changed
> to be a custom weapon of the openrac-weapons framework: it uses borrowed id 33
> instead of item 15, and the framework gives it, keeps its ammo, XP and save,
> and puts it in hand from its tab in OpenRAC's menu. The steps below about item
> 15, auto-grant, quick select pages, the vendor and `build.py` no longer apply.
> See CHANGES.md for every change.

# Expanded Arsenal | Blaster developer sample for Glawks

**Windows x64, official OpenRAC 1.2.0, SDK API 1.42, GC US 1.01, RAC1 US.**
RACRL's single-weapon test mod, based on the accepted Phase 5.2 menus and
plugin 0.5.5. No modified host, custom launcher, external scripts or checkpoint
are needed to play. Use a disposable game or a separate test card. Normal GC
saves can still be written.

## Try it on Oozla

1. Prepare your own US copies of Ratchet & Clank and Going Commando with the
   same OpenRAC launcher. Keep the original prepared RAC1 data available.
2. Select **Going Commando > Mods > Add a mod > File** and choose the supplied
   ZIP directly. Enable **Expanded Arsenal - Blaster Dev** and the main Mods
   switch. Use solo play, default paused Quick Select and no other mods,
   including other Expanded Arsenal builds or Expanded Quick Select.
3. Launch normally. Reach Oozla in a fresh game or load a disposable Oozla
   save. Wait for gameplay control. The plugin grants Blaster there with
   **100 / 200** rounds and tries to fill an empty Quick Select slot.
4. **Start > Weapons > R2** opens inventory page 2. Select the first cell
   with **Cross**, then resume. **Hold Circle** to fire. A short tap may end
   before the original seven-tick startup. Switch to a stock weapon, then
   return and check the separate ammo count.
5. In **Quick Select**, L2/R2 change the grid, L3/R3 change the wheel and
   L1/R1 rotate its destination. Cross assigns and Square clears. During
   play hold Triangle, switch wheels with L1/R1, point at a filled slot and
   release Triangle. Wheel 1 opens first. The other two start empty.

The optional Barlow path offers the unowned weapon at the Help Matron for
2,500 bolts. Use Oozla for the registration test. Exit the game and disable
the mod before normal play.

**Check the log.** Look for `registered key=rac1.blaster slot=15`,
`Blaster selected=1` and `First Blaster shot`. A registration refusal can
indicate an occupied slot, incompatible data or a missing prop. For an asset
failure, verify both prepared US games and a writable plugin folder, then
reinstall from the clean ZIP. Set `TRACE_BLASTER` in `src/blaster_mod.c` to
1 and rebuild for verbose SDK logging.

## Rebuild or modify

Extract the ZIP to an empty writable source folder. Use Python 3.12 and the
LLVM Windows x64 tools on PATH (tested with LLVM 21.1.8). Run this in the
folder containing `openrac-mod.json`.

```powershell
python -B build.py
```

The script uses only Python's standard library, `clang`, `llvm-dlltool` and
`lld-link`. The two required SDK headers are included unchanged. The .def
files generate import libraries for Windows' msvcrt.dll and kernel32.dll.
No game data, SDK checkout or compiler-specific project files are needed at
build time. Output goes to `lib/windows-x86_64/blaster.dll`. With GC closed,
replace that DLL in the installed mod or reinstall your rebuilt source folder
using the launcher's folder option where available. The installed folder is
`<install>/active/rac2/data/plugins/racrl-blaster-dev/`.

## Registration handoff

Start at `src/blaster_mod.c`. The plugin builds as one C11 translation unit.
The local headers are private implementation modules and include order matters.
Keep the simulation in `blaster.h` (trigger, launch, advance),
`blaster_target.h` and `blaster_play.h` when replacing the following adapters.

| Area | Current workaround and integration point |
|---|---|
| Identity | `registry.h` defines `original` and `arsenal`. `plan_bindings` maps stable key `rac1.blaster` and projectile token `SOURCE_BLASTER` to **one dormant GC item, 15**. `catalog.h` assumes 56 native entries. Replace `attach_slot`, `binding_for` and the fixed lease with the official handle lookup. |
| Record and grant | `frame` calls `bind_item` per load. It checks the empty row signature, aliasing, ownership and order space, then initializes the existing 224-byte record. It borrows hand settings from Gravity Bomb (42, class 3299). `give`, `locate` and `quick_grant` handle ownership, the packed six-bit item list and wheel placement. Replace these and raw `ROW/OWN/AMMO/XP/HAND` access with host registration, grant and state operations. |
| Equipment | `equipment.h` isolates the held object's update, fire input and native ammo spend. `presentation.h` hides that instance and attaches the RAC1 prop. Use host equip, fire and held-model callbacks when available. The plugin runs its own shots without Lancer projectiles. |
| Combat | `gc_damage.h` maps the launch token in `source_item`. `deliver`, `read_hit`, `inspect` and `died` track hit receipts and correct neutral lethal credit around GC's death callback. Pass a persistent weapon handle through damage and XP instead of consulting the current hand. |
| UI and economy | `icons.h::install_icon`, `grid.h::grid_page`, `page_pad`, `pages.h` and `vendor.h::vendor_list` supply icons, grid cells, wheels and the Barlow offer. Move IDs, text, icon, price, pickup and XP metadata to host providers. Remove superseded hooks from both the entry point and manifest. |
| Saving | `session.h::serialize_stock` temporarily removes the session item from the inventory fields presented to GC's serializer, then restores live fields. Replace this with host serialization by stable key. |

**Limits.** Only Oozla and Barlow are in scope. Guest addresses, record layouts,
icon tables, audio offsets and prepared file fingerprints are version-specific.
Adding another entry to the array is unsafe. There is no Gold upgrade, campaign
migration or persistence for extra wheels. GC 1.2.0 lacks the card filter used
by RAC1. The serialization guard is best effort. It does not suppress saves,
reverse purchases or protect savestates. Its field swap was checked with a
synthetic serializer, not a full campaign round trip.

## Local data and attribution

`reads_games` and `game_data_dir` locate prepared RAC1 data. `src/assets.h`
checks the US layout and caches the class 168 model, its two textures and
four decoded cues under the installed mod's `local/` directory for the SDK's
relative-path loaders. The HUD icon and the 30 firing poses sampled by
`barrel.h` stay in memory. The two shipped `local/falloff.*` files are a
procedural soft disc generated by `billboard.py`. **Redistribute only the clean
ZIP. The installed folder acquires private game assets.**

- RACRL plugin and build files carry GPL-3.0-or-later notices. See `LICENSE`.
  The derivative work can be used under GPL v3 with the GPL v3 references below.
  Game data and trademarks remain with their owners.
- OpenRAC `8d19210356c18cf36892b35d9183c25938127168` supplies the MIT
  SDK headers (`sdk/LICENSE`). Our WAD and ADPCM readers adapt
  `extractor/formats.py` and `extractor/audio.py`
  (`notices/OpenRAC-extractor.txt`).
- US firing and projectile translation follows Lombyte
  `5497cf4394bb60bac5d8a82504df76c04656c186`,
  `src/overlays/shared/weapons/blaster.c` and `blaster_shot.c`.
  GC layout reference is OpenRAC/rac2-gc-decomp
  `db2cd12ba94a36e53991fdf03afa13a544ea74b5`, `src/game`.
  These source references carry GPL v3. The earlier GC MIT notice is in
  `notices/RAC2-early-MIT.txt`.
- Glawks' Expanded Quick Select `64e822bd8b210bb6419b06acb7a1e4410155f61d`,
  `src/rac2.cpp`, informed the paused controls and live views
  (`notices/Expanded-Quick-Select.txt`). No upstream mod is required.
