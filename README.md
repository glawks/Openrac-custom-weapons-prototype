# OpenRAC custom weapon framework: standalone prototype (Ratchet & Clank: Going Commando)

A prototype of a future OpenRAC SDK feature: custom weapons with their own identity, registered
by mods, that the engine runs by borrowing a native item id only while it has to see them. It is
built as an independent native mod on the released OpenRAC mod SDK (1.42.4) and does not change
the SDK, the port or Expanded Quick Select.

Target discs: NTSC-U v1.01 (`ntsc`), PAL (`pal`), NTSC-U v2.00 (`ntsc2`).

## Status

| Phase | State | Where |
|---|---|---|
| 0. SDK, engine and environment | done | [docs/00-environment.md](docs/00-environment.md) |
| 1. Borrowed id safety | source analysis done; **runtime check pending** (no id is cleared yet) | [docs/01-borrowed-id-safety.md](docs/01-borrowed-id-safety.md), [probes/id-probe](probes/id-probe) |
| 2. Core registry | done: engine-free, 208 unit checks | [docs/03-phase2-registry.md](docs/03-phase2-registry.md), [src/core](src/core) |
| 3 to 5. Proxy, dummy weapons, test UI | proposed; blocked until an id passes the probe | [docs/02-proposal-next-stages.md](docs/02-proposal-next-stages.md) |
| 6, 7. EQS boundary, SDK extraction | not started | |

Phase 1's result: ids 0, 6, 15, 34, 47, 48 and 52 are used by the game. Ids 1, 11, 33, 35 and 40
have no use in the code of any release, and need the probe's runtime check before any is used.

## Layout

| Path | What |
|---|---|
| `src/core/` | the engine-free registry (no SDK or game headers) and the backend interface |
| `tests/` | host unit tests (`ctest --test-dir build`) |
| `src/backend/rac2/discs.hpp` | every version-specific address the prototype uses, per disc |
| `probes/id-probe/` | stage 1 diagnostic mod: read-only, logs candidate ids' records, the weapons-list table and anything in play that touches them |
| `tools/id-scan/` | the source scans behind Phase 1 (run against an rac2-decomp checkout) |
| `docs/` | every finding, proposal and research write-up as Markdown ([index](docs/README.md)) |

## Build

One step: `build.cmd` on Windows, `./build.sh` on Linux or macOS. It fetches the pinned SDK, builds,
runs the tests and leaves the installable zip in `dist/`. By hand:

```sh
python3 tools/fetch_sdk.py                 # the SDK sdk.lock pins, into .sdk/ (SHA-256 checked)
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build                     # the registry's unit tests
python3 .sdk/openrac-mod-sdk-1.42.4/tools/package_mod.py build/package/orw_id_probe -o dist
```

Install the zip from `dist/` in the OpenRAC launcher's Mods tab.

## Re-running the source scans

```sh
git clone https://github.com/OpenRAC/rac2-decomp && git -C rac2-decomp checkout c1fb0816
python3 -I tools/id-scan/scan_ids.py rac2-decomp /tmp/hits.json     # per-item array elements and item calls
python3 -I tools/id-scan/scan_switch.py rac2-decomp /tmp/sw.txt     # switches, compares, assignments on item-like values
python3 -I tools/id-scan/scan_funcs.py rac2-decomp /tmp/funcs.tsv 1 11 33 35 40   # every literal in item-related functions
```
