# Phase 2: the core registry

Built 2026-12-16. Engine-free C++17 in [`src/core/`](../src/core): no SDK header, no game header, no
native item id. 208 host unit checks pass ([`tests/registry_test.cpp`](../tests/registry_test.cpp),
`ctest --test-dir build`), also under AddressSanitizer and UndefinedBehaviorSanitizer, with no
warnings from GCC (`-Wall -Wextra -Wpedantic`) or Clang.

## What it does

| Brief requirement | Where |
|---|---|
| Unique custom weapon identifiers | `WeaponDef::id`, a string `<mod-id>/<name>` (`[a-z0-9-_/]`, up to 63 characters, the prefix must be the registering mod's id). `Handle` is a per-session number, never saved |
| Names and descriptions | `WeaponDef::name` (1 to 40 printable characters), `description` (up to 240) |
| Icon references | `WeaponDef::icon` (a reference the UI resolves; "" means the presentation's own icon) |
| Maximum and current ammo | `WeaponDef::max_ammo` (0 = endless), `starting_ammo`, `ammo_per_shot`; `WeaponState::ammo`; `set_ammo`, `add_ammo` (clamped, reports leftover) |
| Availability | `WeaponState::owned` (`grant`, `revoke`) and `available` (`set_available`) |
| Registration and lookup | `register_weapon(caller_mod, def)`, closed by `close()` (OpenRAC's `on_mods_loaded`); `find(id)`, `def(h)`, `state(h)`, `owner_mod(h)`, `sorted()` |
| Active weapon tracking | `active()`, `set_active(h)` (refuses unowned, unavailable, or empty without dry fire); revoking the active weapon clears it |
| Independent weapon state | one `WeaponState` per weapon: ammo, cooldown, shot count; `fire(h)` spends that weapon's ammo and starts its own cooldown; `tick(seconds)` runs every weapon's cooldown, in hand or not |

Beyond the brief, because later phases need them and they cost little now:

- **Change tracking**: `revision()` grows on every change; `observe()` gets typed events
  (`Registered`, `Closed`, `Owned`, `Revoked`, `Availability`, `Ammo`, `Fired`, `Activated`,
  `Loaded`). A UI such as EQS can compare the revision each frame.
- **Persistence**: `save()` and `load()` write and read a small versioned binary keyed by string id
  for the mod's save sidecar (`save_data_set`). Records of weapons not registered this session are
  kept dormant and written back, so removing a weapon mod and reinstalling it loses nothing.
  Corrupt data is refused without changing anything. `reset()` is a new game.
- **Party consistency**: `sorted()` orders weapons by string id and `layout_hash()` hashes their
  definitions, so two machines with the same mods agree regardless of load order.
- **Backend boundary**: [`src/core/backend.hpp`](../src/core/backend.hpp) declares what the core will
  ask a game backend (request a weapon in hand, report what is in hand, tick, guard the game's
  save). Phase 3 implements it for RaC2; nothing calls it yet.

## Deliberate limits

- Single-threaded: everything runs on the game's thread, as every OpenRAC mod callback does.
- No C API or service yet. The public `openrac-weapons/registry` and `/catalog` service tables
  from the design come in phase 6, once the backend has shown which fields are real.
- No experience, levels or vendor data: those depend on phase 3's findings (stock weapons read
  their own record row, see [02-proposal-next-stages.md](02-proposal-next-stages.md)).
- Cooldown is not saved (a load starts every weapon ready).
