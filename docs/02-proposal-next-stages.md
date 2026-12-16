# Proposal: phases 2 to 5 (for review before any code)

The brief asks for each stage's approach and risks to be agreed before it is built. This is that
proposal. Nothing in it is implemented yet. Phase 3 and later must not use a borrowed id until
one passes the runtime checklist in [01-borrowed-id-safety.md](01-borrowed-id-safety.md).

## A finding that changes the design

Stock weapon code reads **its own** record and experience by a constant id, not by the id in
hand. The Lancer's held-moby update (`src/levels/shared/L00_003A6C30-g8.c`) spends ammo for the
id in hand (`weapon_spend_ammo(-1, 1)`, `get_ammo(-1)`), but reads damage and shot speed from
`g_item_slot_to_record[0x1E]`, the Lancer's row. Across the decomp, code for 29 ids (most weapons, and some
gadgets) reads its own row this way: the Lancer in 23 places, the Bomb Glove in 73, the Gravity
Bomb in 16, the Pulse Rifle in 16, and others.

So, for a proxy whose record is a copy of the Lancer:

- **Ammo, the hand, the HUD icon and the quick select follow the proxy id.** These can be custom.
- **Damage, shot speed and rate follow the Lancer's own row.** Writing them into the proxy's row
  does nothing. Writing them into row 30 changes the player's real Lancer.
- **Experience is likely credited to the Lancer.** Kills credit the id in the killer's data
  (`SetDeathBits`, +0x17). This needs a runtime check; if it holds, a custom weapon would level
  up the vanilla Lancer unless the framework moves the experience back.

The design's "reskin with custom stats through the proxy record" therefore does not work as
written. Custom stats have to come from the framework itself. The options are: gate firing on
the host side (input or ammo), add damage through `Moby_PostHit`, or fire custom shots through
`moby_spawn_live`.

## Phase 2: core registry (no engine dependency)

Plain C++17 in `src/core/`, with no SDK or game header, unit-tested on the host:

- `WeaponId`: a string `<mod-id>/<name>`, validated (`[a-z0-9-_/]`, up to 63 characters, the
  prefix must be the registering mod's id). Native ids never appear in the core.
- `WeaponDef`: name, description, icon reference, presentation (an opaque token the backend
  resolves), maximum ammo, starting ammo, ammo per shot, cooldown in seconds, flags, callbacks.
- `WeaponState` per weapon: owned, available, current ammo, cooldown remaining, plus opaque
  backend state.
- `Registry`: register (open until `on_mods_loaded`, then closed and sorted by id), lookup by id
  or handle, iteration, `active()` / `set_active()`, a change counter, and observers.
- `Backend` interface: what the core asks a game backend to do (bind, unbind, equip, read back).
  RaC2 implements it in `src/backend/rac2/`. RaC1 could implement it later over
  `rac1_weapon_register`.

Risks: low. The main one is freezing the public C API too early, so it stays at version 0.x and
is documented as unstable.

## Phase 3: native id proxy

| | A: one borrowed id, shared | B: one borrowed id per weapon |
|---|---|---|
| Ids needed | 1 | one per weapon (at most 5 candidates) |
| Switch A to B | The game sees no id change. The proxy goes through a native equip of another item (for example the wrench, id 10) while the framework swaps its record, ammo and state, then the proxy is equipped again | An ordinary native switch between two ids |
| Held model, animations | The proxy's held moby is destroyed and made again from the new record's class on re-equip | Native |
| Cooldown, charge, held moby variables | Reset by the re-equip; cooldown is tracked by the host per weapon | Native per id |
| Shots in flight | Carry the presentation's or the proxy's id, so they are attributed by shot serial (`on_weapon_fire`), never by id | Native |
| Answers the question "several weapons without a permanent id each"? | **Yes** | No: it is the fallback |

**Recommendation: build A as the proof of concept.** It is the only option that answers the
brief's question. Its one extra step, an intermediate native equip, uses the engine's own switch
path rather than patching around it. B (and the design's two-proxy ping-pong, which needs two
verified ids) stays as the fallback if A shows stale state.

Phase 3 risks, each with a test:

1. `Item_Equip(10)` then `Item_Equip(proxy)` may not run in consecutive ticks. Check with the
   hand at hero +0x1248 and the held moby at +0x1220.
2. The record class at +0x14 (held moby) may be cached when the level loads, so a different
   presentation per re-equip may not take effect. Test by switching between a Lancer copy and a
   Gravity Bomb copy.
3. The HUD icon and ammo may be cached at equip time (the HUD cache EQS writes). Check after
   every switch, after respawn and after a level change.
4. Experience credited to the presentation's id (above).
5. Owned proxy bytes leaking into vendor ammo rows, crate ammo drops, collection progress and the
   save. Mitigations: hook `Vendor_BuildList`, keep the proxy owned only while bound, and restore
   vanilla bytes around `Save_Serialize`.
6. Presentations limited to weapons whose held model the level has loaded. Use only the Lancer
   (30) and the Gravity Bomb (42), which `level_grant_starting_items` gives on every level.

## Phase 4: two dummy weapons

- **Test Weapon A** (`orw-test/pulse`): presentation Lancer (its projectile), host cooldown
  0.15 s, 120 rounds maximum, its own ammo.
- **Test Weapon B** (`orw-test/lobber`): presentation Gravity Bomb (another projectile, shot class
  3300), host cooldown 1.0 s, 12 rounds maximum, its own ammo.

The cooldown is enforced on the host by holding the fire button off in `on_pad` while the
weapon's cooldown runs. This changes no engine structure and does not touch the vanilla records.
Damage stays the presentation's.

Both weapons share one borrowed id. Each keeps its own ammo, cooldown and identity in the
registry.

## Phase 5: minimal test interface

No wheel. A debug hotkey (configurable, default a keyboard key so the pad is untouched) cycles
`none → A → B → none`, plus an on-screen line (`hud_text_set` or an overlay) showing: registered
weapons, the active one, the bound native id, each weapon's ammo and cooldown. Every bind, unbind,
swap and refusal is logged with a `[orw]` prefix.

## Phase 6 and 7

These are documents first: the catalog service the design already specifies (EQS reads it only if
present, and the framework never names EQS), and an extraction map of `src/core` (shareable with
RaC1), `src/backend/rac2` (game-specific) and the public header.
