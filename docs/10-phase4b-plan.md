# Phase 4b plan: a custom weapon with a model of its own (prop presentation)

Status: **approved (Lancer base) and built** as openrac-weapons 0.5.0. Test steps:
[11-phase4b-testing.md](11-phase4b-testing.md).

Phase 4 showed custom weapons only through a stock weapon's look (Lancer, Gravity Bomb). The
review of RACRL's Blaster port ([09-racrl-blaster-review.md](09-racrl-blaster-review.md)) showed
the SDK can put a mod's own model in Ratchet's hand. Phase 4b proves only that, inside the
framework, on proxy 33, on all three discs: a third test weapon that **holds the RaC1 Blaster's
model**. Custom firing and damage are a later stage (4c).

## Scope

- In: a "prop" presentation in the RaC2 backend; one test weapon `openrac-weapons/test-c`
  ("Test Blaster") that uses it; getting the model from the player's own RaC1 data.
- Out: RaC1 Blaster firing, shots, sounds, HUD icon, muzzle effects (4c). Test-c fires as its
  base look does (Lancer rounds) in this phase.
- License: all of 4b is our own code over SDK calls, so it stays MIT. No RACRL code is used.

## How it works

### Presentation

`WeaponDef` gets an optional `model` (a .glb path) plus `model_scale` and `model_offset`
(translation and rotation, to line the grip up). The stock `presentation` stays: it gives the
hand pose, animations and fire. Test-c uses the **Lancer (30)** as its base, since the Blaster
is a rapid-fire gun too.

While the proxy is in hand with a weapon that has a model, the backend (new `PropPresenter`,
behind the Engine interface so the logic stays host-tested):

1. Makes the prop once per level load (`prop_create`; props die with the level).
2. Finds the hand attach point (`hero_held`, the piece in slot 0) and attaches the prop there
   (`prop_attach` with `OPENRAC_ATTACH_HELD`, offset = scale and grip offset).
3. Hides the game's held Lancer moby (`moby_hide`; since SDK 1.18 the port keeps a held piece
   hidden while it stays in hand).
4. Plays the model's idle clip if it has one (`prop_animate`), held still otherwise.
5. Undoes all of it the moment the proxy leaves the hand, a switch starts, a level changes or
   the menu releases the hand.

The overlay HUD and menu are unchanged; test-c appears as a third weapon.

### Getting the model

The model is RaC1 game data, so it is never in the repo or the zip. OpenRAC's prepared RaC1
data already holds it as a .glb (`port/<version>/level_00/mobys/moby_168.glb` and its two
textures, per the review). The mod declares `"reads_games": ["rac1"]`, asks `game_data_dir("rac1")`
at load, and copies those three files into its own folder (`prop_create` only reads the mod's
own folder). If RaC1 is not installed or the copy fails, test-c logs why and falls back to the
plain Lancer look, so nothing else breaks.

### Discs

No new RaC2 addresses: props, `hero_held`, `moby_hide` and `game_data_dir` are SDK calls. The
proxy logic is Phase 3/4's. So 4b targets NTSC-U, PAL and v2.00 from the start. The RaC1 data
can be any RaC1 version the user has prepared.

## Unresolved risks

1. **Writing into the mod's folder.** The SDK's sanctioned folder for a mod's files is
   `data_dir`, but `prop_create` only reads the mod's own folder. RACRL's mod copies into its own
   folder on Windows and it works for them. If ours is refused, fallback above, and Phase 7
   notes a request to OpenRAC: `prop_create` from `data_dir`.
2. **Grip alignment.** The Blaster model's origin and scale vs the Lancer's attach point are
   unknown. RACRL used a scale of 7/48 on the hero's grip joint (a fact from their notes, not
   code). Scale and offset will be settings, tuned in game with a screenshot or two.
3. **The Lancer's own muzzle effects** still come from where the hidden Lancer would be. Fine for
   a presentation test; custom fire (4c) replaces them.
4. **Hidden piece reappearing.** If the game shows the held moby again on some path (cutscene,
   swim, ship), the Lancer could flash on top of the Blaster. The test plan covers those.
5. **Prop limit.** 256 props for all mods; we use one.
6. **RaC1 data layout.** File names may differ between OpenRAC releases or RaC1 versions. The
   mod checks the files exist and logs the path it tried.

## Test plan (NTSC-U first, then PAL and v2.00)

1. Put test-c in hand: the Blaster model in Ratchet's hand, no Lancer visible.
2. Walk, jump, strafe, shoot: the model stays in the hand. Screenshot for the grip offset.
3. Switch to test-a, test-b, the wrench and a stock weapon: the prop goes, the stock look comes
   back each time.
4. Level reload, death, save and load, flight: test-c comes back with its model.
5. Cutscene and swimming with test-c held: no Lancer flash.
6. With RaC1 data renamed away: log says why, test-c shows the Lancer, nothing else changes.

## After this

Phase 4c (a separate GPL-3 mod, `mods/rac1-blaster`): the Blaster's own fire, shots, sounds and
damage credit, using what the review found (custom fire flag, hits credited by weapon handle).
Then Phase 5 (test UI).

## Version

openrac-weapons 0.5.0. No save format change.
