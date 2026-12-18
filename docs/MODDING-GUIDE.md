# Making a custom weapon for openrac-weapons

For mod authors. The framework is experimental (service v1, Going Commando,
SDK 1.42). Working example: [glawks/blaster-example](https://github.com/glawks/blaster-example)
(C, RACRL's RaC1 Blaster ported onto the framework; GPL-3.0, in its own repo).

## What the framework does for you

- Shows your weapon through a borrowed item id (33), so you never touch item
  rows, the inventory, the vendor or the save.
- Keeps its ammo, XP and level in its own save data.
- Gives kill XP to your weapon, not to the stock weapon whose look it borrows.
- Puts it in hand from its tab in OpenRAC's menu, and blocks the stock fire.

## What your mod does

The weapon itself: its shots, its model (optional), its sounds and its hits.

## 1. Manifest

```json
"requires": [{ "id": "openrac-weapons", "version": ">=0.8.0" }]
```

This makes your mod load after the framework. Add `"reads_games": ["rac1"]` if
you copy files from another game's prepared data.

## 2. Find the service and register

Include `include/openrac-weapons/service.h`. Look the service up in
`on_mods_loaded` (not in your load), and register before the game's first tick:

```c
static const orw_service_v1 *orw;
static uint32_t weapon;

static void on_trigger(void *user, const orw_trigger *t) {
    if (t->held && t->ready && orw->shoot(weapon) == ORW_OK) {
        /* fire one of your shots */
    }
}
static void find_framework(void *user) {
    openrac_service s = {.size = sizeof s};
    if (api->service_find(self, ORW_SERVICE_NAME, ORW_SERVICE_VERSION, &s) != OPENRAC_OK)
        return; /* framework missing */
    orw = s.table;
    orw_weapon_desc d = {.size = sizeof d,
        .owner = "my-mod", .id = "my-mod/my-gun", .name = "My Gun",
        .description = "What it does.",
        .look = 42,              /* stock weapon whose hand pose it borrows */
        .max_ammo = 200, .starting_ammo = 100,
        .cooldown_seconds = 0.1f,
        .flags = ORW_FIRE_CUSTOM,
        .level_count = 3, .level_xp = {3000, 9000},
        .level_max_ammo = {200, 250, 300}, .ammo_price = 5};
    orw->register_weapon(&d, on_trigger, NULL, &weapon);
}
/* in openrac_mod_load: */
api->on_mods_loaded(mod, find_framework, NULL);
```

In C++: `mod.service<orw_service_v1>(ORW_SERVICE_NAME, 1)` in `on_mods_loaded`.

Ids are `<your mod id>/<name>`: lowercase letters, digits, `-` and `_`.

## 3. Firing

With `ORW_FIRE_CUSTOM` the framework calls your trigger callback every tick
your weapon is in hand, with `held`, `pressed`, `ammo`, `level` and `ready`.
Call `shoot()` once per shot: it takes the ammo and starts the cooldown. If you
keep your own fire rate, set `cooldown_seconds` to 0.

Don't read the fire button (Circle) in your own `on_pad`: the framework masks it
first, so you'd never see it pressed.

## 4. Hits and XP

Either:
- call `post_hit(weapon, victim_slot, damage, pos, vel)`. The game counts the
  hit, and the kill, for your weapon; or
- send your own `moby_hit` and set the dying moby's credit byte to 33 before
  `Moby_RecordDeath` (what the Blaster example does).

Either way the framework moves the XP to your weapon. Crates never give XP.

## 5. Model in hand (optional)

- **Let the framework do it:** set `model_game` and `model_source` (for example
  `"rac1"`, `"level_00/mobys/moby_168.glb"`), plus scale, offset and rotation.
  Animate it with `model_animate`, and get its matrix with `model_frame` (for
  the muzzle).
- **Do it yourself:** leave the model fields empty, then `prop_create` and
  `prop_attach` to hero joint 56. Hide the stock held moby with **both**
  `moby_hide` and `moby_visuals(class -1)`: one alone isn't enough.

## Pitfalls we hit

- The SDK packager only puts the manifest, your library, the README* and
  LICENSE* files, and a declared `"assets"` folder in the zip. Other files
  (billboards, sounds) must be embedded and written out at load.
- Find your mod's folder with `api->plugins_folder()` + `/<mod id>`, not
  from the DLL's own path.
- The rac2 port gives mods no `collision_line` and no `particle_spawn_ex`. Use
  `collision_triangles` and props, with blend ADD for glows.
- Don't borrow item ids yourself. Phase 1 found item 15 and several others
  unsafe. The framework only uses ids the probe cleared.
- `on_moby_hit` can only be taken by one mod.

## Limits today

- One borrowed id: only one custom weapon can be in hand at a time.
- Equipping is from OpenRAC's menu until Phase 5 adds quick select pages.
- The framework runs on NTSC-U, PAL and v2.00. Your weapon's own hard-coded
  addresses decide which discs it supports.
