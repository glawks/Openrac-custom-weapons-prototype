# 17. Phase 5 plan: custom weapon pages in quick select (draft)

Status: step 1 passed; step 2a built 17 Dec 2026 (openrac-weapons 0.10.0). Later steps need approval.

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
   *Built as:* while a custom weapon is bound, the framework keeps 33 in the
   first empty slot (setting `quick_select`), and takes it out when nothing
   is bound and around saves. The game's own wheel then equips it.
2. **Assigning from the Weapons page** (user, 17 Dec): custom weapons get their
   own page(s) in Start > Weapons, so they can be placed in quick select slots
   like stock weapons, as RACRL's and EQS's pages do. Each placed slot holds 33
   and the framework remembers which weapon that slot means, binding it on commit.
3. **A full page.** A button (to choose; not L3+R3 or F-keys, which are taken)
   switches between the stock slots and a page of up to 8 custom weapons;
   leaving the wheel or the level puts the stock slots back.
4. **Icons.** Each slot shows its own weapon's icon (HUD cache per slot, or a
   small overlay over the wheel if the cache can't hold different icons for one id).
5. **More pages** when there are more than 8 custom weapons.

## Risks

- All slots hold the same id 33; the game may merge or reject duplicates.
- Icons come from id 33's single row (step 3).
- With EQS on, both mods would write the same slots: Phase 5 runs with EQS off;
  sharing is Phase 6.
- Addresses are v1.01; PAL and v2.00 need EQS's offsets for them.

## Step 1 test (0.9.0)

1. Put a custom weapon in hand from the Custom weapons tab.
2. Open quick select: one empty slot now shows the weapon (with the look's icon).
3. Switch to a stock weapon from the wheel, then pick that slot: the custom
   weapon comes back. Log: `quick select: 33 put in slot N` and
   `the game put 33 back in hand`.
4. Save, reload: the slot is empty until you put the weapon in hand again.

### Step 1 result (NTSC-U, 17 Dec 2026): PASS

The slot is selectable and brings the Blaster out. As expected with one
borrowed id, the slot shows and equips whichever custom weapon was put in hand
last: after putting the Test Rifle (Lancer look) in hand from the menu, the slot
turned into the Lancer icon and brought out the Test Rifle. Step 2 fixes this:
each slot remembers its own weapon and the framework binds that one on commit.

## Step 2a (0.10.0): each slot remembers its weapon

- Each custom weapon put in hand from the menu takes the first empty slot,
  once. That slot keeps meaning that weapon (`m_quick_weapon`).
- The framework now hooks the game's own `Item_Equip`. When the game equips 33,
  it reads the slot the wheel closed on (0x1B1900, EQS's kWheelClosedSelection,
  NTSC-U v1.01 only) and binds that slot's weapon first. From one custom weapon
  to another it switches through the wrench itself.
- If nothing can be bound, the game's equip of 33 is refused (33's own row is a
  cut weapon with no code).
- A slot the player clears or overwrites is forgotten. Slots are still emptied
  around saves and lost on reload (saving them is step 2b, with the pages).
- Icons: every 33 slot still shows the last bound weapon's look (step 4).

Test: put the Blaster in hand from the menu, then the Test Rifle. Two slots now
hold 33. Pick a stock weapon, then each slot: each brings its own weapon. Also
go straight from the Blaster's slot to the Test Rifle's. Log lines:
`quick select: <id> put in slot N`, `game equips 33 (wheel slot N): <id>`.

### Step 2a run 1 (0.10.0, NTSC-U): slots made, but each brings the last weapon

Three slots were made correctly (3, 4, 5), but every one brought back the last
custom weapon. The log has no `game equips 33` line: the wheel does not call
`Item_Equip`, so the hook never saw it. 0.10.1 follows the wheel's closed
selection (0x1B1900) each tick instead: a change to a custom slot binds that
weapon before the game equips 33, or switches through the wrench when a custom
weapon is already in hand. It logs `wheel selection A -> B` to check the address.

The same run loaded a save at level 6 and the game put 33 in hand with class
2076 (missing-function error). Likely cause: the save's "last held" item
(0x1A7A04, which RACRL's session.h also swapped) was 33. 0.10.1's save hook puts
the wrench there and restores it after (NTSC-U only). Existing saves with 33
there will do it once more; re-save after loading.

### Run 2 (0.10.1): still the last weapon

No `wheel selection` line at all: the value never changed. 0x1B1900 is a level
program global (RACRL's EQS-based grid.h reads its neighbours 0x1B18D0..0x1B18F8
through `relocate_data`), and 0.10.1 read the raw address. 0.10.2 relocates it.
The 2076 error at load came again from the old save (made before 0.10.1).

### Run 3 (0.10.2, NTSC-U): PASS for switching

`wheel selection` now follows the wheel (-1 closed, 0..7 the slot). Three slots
(3 test-a, 4 test-b, 5 Blaster) each bring their own weapon, also straight from
one custom slot to another (through the wrench). Known gap: every 33 slot shows
the icon of the weapon bound now (step 4). The first load of the old save still
gave the 2076 error; the reload after saving with 0.10.2 did not.

## Step 2b (0.11.0): slots survive save and reload

The slots' weapon ids are written after the registry's bytes in the mod's save
data as a trailer (`[8 x (u8 len, id)] "OQS1" [u32 trailer length]`), read from
the end so older saves still load. After a save loads, each saved slot gets 33
back if the slot is still empty and the weapon is owned (log: `quick select:
<id> back in slot N from the save`).

Test: give the three weapons slots, save, quit to the title (or restart), load:
the slots are there and each brings its own weapon. Icons are still step 4.

### Step 2b run 1 (0.11.0): slots restored but drawn empty

The log shows all three slots put back right after the load (`back in slot
3/4/5 from the save`), and picking slot 5 bound and equipped the Blaster. But
the slots looked empty until a weapon was put in hand from the menu. Cause: the
wheel draws a slot whose item is not owned as empty, and 33 is only owned while
something is bound; after a load nothing is. 0.11.1 binds the first slot's
weapon (row only, nothing equipped) whenever slots hold 33 and nothing is bound.

### 0.11.1: saving blocked with the Blaster in hand

The save screen's Yes did nothing, only with the Blaster (a custom-fire weapon)
in hand; with all mods off, or other weapons, saving worked. The framework held
Circle up whenever a custom-fire weapon was in hand, menus included. 0.11.2 only
does that (and only reports the fire button) while the game is in play.

The same run's load gave no `back in slot` lines: the save's slots seem to have
held 33 already, so the "empty slots only" restore skipped them and the sweep then
cleared them. 0.11.2 restores over a slot that holds 33 too.

### Step 2b run (0.11.2, NTSC-U): PASS

Saving works with the Blaster in hand, and after reloading all three slots come
back (`back in slot 3/4/5 from the save`), are drawn, and each brings its own
weapon. The Blaster, in hand at the save, is put back in hand after the level
start. Remaining Phase 5 work: per-slot icons (step 4) and Weapons-menu pages
copied from EQS (step 3, later).

### 0.11.3 run and 0.11.4 fix (17 Dec)

- The Save_Serialize hook runs many times a second (front end too), so it is not a save signal. 0.11.4 drops its log and forced store.
- Cause of the lost slots: loading a save from the pause menu, the game empties the quick select slots before the new level. The sweep forgot all three slots, the mod set its data to 152 bytes with no slots, and the port wrote that beside save 3 during the load (the port writes whatever the mod set last, at each save file write). The next start read it back.
- 0.11.4: the slots are only forgotten, restored or given, and the save data only set, while `play_status` is PLAYING. In menus, loads and level changes only the wheel is followed. Slots of a load not yet put back are saved as the save's own.
- Test: give slots, save, quit the game, start it, load. Look for `save data now ... quick select ...` and `quick select slots read from the save: ...`.
- 0.11.4 PASS (NTSC-U, 17 Dec): save, full restart, load gave `quick select slots read from the save: 3=test-a, 4=test-b, 5=blaster`, all three back and each slot switches to its own weapon. Known small issue: the Blaster that was in hand at the save did not come back in hand at level start ("the proxy never reached the hand (hand 10)"); the player starts with the wrench and the slots still work.

## Step 4: per-slot icons (0.12.0, 18 Dec)

Approach: the wheel draws from a picture cache that `weapon_menu_init_slots` (decomp src/game/0028BCE8-g8.c) fills from each slot's item row +0x3C. Every slot of 33 gets the proxy row's icon, which is the bound weapon's look. Each tick the framework finds the live cache the way EQS does (page list 0x1B18D4, slot count 0x1B18D0 = 8, page index 0x1A8D48 = 0; all relocated; entries 0x1C bytes, icon u32 at +0, item s32 at +0x18). For each slot whose cache item is 33 and that has a custom weapon, it writes the icon of that weapon's look row. Stock slots are never written. NTSC-U v1.01 only for now.

Risks:
- Two weapons with the same look (test-b and the Blaster both use the Gravity Bomb) still share a picture. Custom pictures would need a new icon id or texture, which the SDK does not offer for the wheel. A later step could let a weapon name an `icon_item` to borrow any game icon.
- EQS checks the cache icons against each native item's row before it projects its extra pages. With a changed icon on a 33 slot, EQS may log "HUD cache mismatch" and skip its extra page. The framework does not depend on or change EQS. If this happens, a setting can turn the icons off.
- If the game redraws from the cache in the same frame that it rebuilds it, the bound weapon's icon may flash for one frame.

Test: give the three weapons slots and open the wheel. Slot 3 (test-a) should show the Lancer, and slots 4 and 5 the Gravity Bomb, whatever is in hand. Look for `quick select: slot N shows the icon of ...`.

### Step 4b: a weapon's own icon (0.13.0, racrl-blaster 0.2.0)

The user pointed out that RACRL's Blaster already shows a fully custom icon. RACRL's `icons.h` adds a new icon key (61515) to the game's HUD icon tables (relocated 0x1B1888, in the level's arena, via the game's allocator func_0028B2B8). It then puts that key in the item row's +0x3C, which is where both the wheel and the HUD read it from.

- Framework: new service call `set_icon(weapon, icon)` (check `size`). The framework uses the key in that weapon's quick select slot, and in row 33's +0x3C while the weapon is bound. It forgets the key at the next level load, because the tables are rebuilt with each level. 0 goes back to the look's icon.
- racrl-blaster 0.2.0: RACRL's `icons.h` is copied unchanged. On the first playing tick of each load it installs the key (unless the key is already in the table) and calls `set_icon`.
- The icon install code stays in the GPL mod. The MIT framework only takes a key. Other modders add their own icon the same way.

Risks: the install allocates from the level's arena on the first playing tick. RACRL did the same inside its own bind step, but at a different moment. If the table layout checks fail, the Blaster logs "icon 61515 not installed" and keeps the Gravity Bomb icon.

Test: the Blaster's slot and HUD show the RaC1 Blaster picture, test-a shows the Lancer, and test-b shows the Gravity Bomb. This should hold after a planet change and after a save reload. Look for `[racrl-blaster] icon 61515 installed` and `[orw] racrl-blaster/blaster shows icon 61515`.
- 0.13.0 + racrl-blaster 0.2.0 PASS (NTSC-U, 18 Dec): `icon 61515 installed`, per-slot icons right after a reload. The first load that run found no mod data for save 3 (`taken (0 mods)`: that save had been written without the mods), so the slots had to be set again once. The Blaster-in-hand-after-load issue is still open: at level start the game swaps the proxy for the wrench and the re-equip fails, then the first slot's weapon is bound.
- Second 0.13.0 run (18 Dec): after a restart and load, the Blaster came back in hand this time ("put back in hand after the level start ... in hand: ok", after the intro cutscene). The earlier failures look like timing: the re-equip waits a fixed time and the level-start cutscene can outlast it. If it happens again, the fix is to wait for `control at frame` (PLAYING) before giving up.

### 0.17.0 (18 Dec): the framework's own copy of its save data

Problem (found 18 Dec): the port writes `<save>.moddata` each time the game writes a save, with
what the mod set last. Loading a save makes the game rewrite it before the mod has set anything,
so in a fresh run the port deletes the `.moddata` it has just read. Custom weapon XP, ammo and
quick select slots survive only if the player saves again before quitting.

Fix: when a save loads with data, the framework keeps a copy in its own folder
(`data_dir()/save-copies/<fingerprint>.bin`, magic `ORWC` + the data, newest 32 kept). The
fingerprint is a hash of the loaded save's own weapon state: owned flag, XP and mod bits of every
item but the proxy (33). When a save loads without data, the copy with the same fingerprint is used
and given back to the port with save_data_set, so the next save writes `.moddata` again. A save
written later has other XP or items, so an old copy does not match it. No copy is made or used when
no item has XP (a new game's state), so a new game never picks up old data.

Logs: `save's data copied (fingerprint ...)`, `the save came without its .moddata: restored from
the framework's copy (...)`, `no data with the save and no copy for it (...)`.

Test: load a save with custom weapons (log: copied), quit without saving, restart, load the same
save: the weapons, XP and quick select slots are back (log: restored).

### 0.18.0 (18 Dec): the weapon in hand comes back after a load

The weapon in hand is already saved (the registry's active weapon) and put back after a level start,
but only once: after a fixed 30 ticks, and lost if the level's intro cutscene was still running
(the request or the switch failed). Now the put-back waits until the player is in control
(play_status PLAYING), and if the request or the switch fails it is tried again every 60 ticks, up
to 10 times. Log: `put <id> back in hand after the level start (hand N): ok`, or on a failed switch
`will try <id> again (N tries left)`.

Test: hold a custom weapon, save, restart, load (also on a planet with an intro cutscene): the
weapon is back in hand once you have control.
- 0.17.0 + 0.18.0 PASS (NTSC-U, 18 Dec): restart + load said "restored from the framework's copy", slots and weapons back; test-b back in hand on the second try after the intro cutscene. Open: every custom quick select slot is item 33, so the wheel shows the bound weapon's name (test-b's look row 82 = Ultra Mini-Nuke) for any custom slot and tints all of them as equipped.

### 0.19.0 (18 Dec): custom names on the quick select wheel

Every custom slot is item 33, and the wheel writes the name of the hovered slot's item from its row
(decomp `weapon_wheel_draw`: `GetLocalizedString(table[record_of[cache +0x18]].localizedName)`,
row +0x48). Row 33 is a copy of the bound weapon's look, so every custom slot showed that look's name
(test-b's row 82 is Ultra Mini-Nuke). The cache's item (+0x18) can't be changed per slot: the wheel
equips it and copies it back into the quick select slots.

Fix: while the paused wheel is open (game state 4, argument 7, as EQS checks) over a slot holding 33,
row 33's name id is set to 0xFFFF, which the game does not have, so it writes no name. (It returns
`&g_misc_data_block`, D_001A8D28; the first time, the log shows its bytes, which should start with
00.) The overlay writes the slot's own weapon's name in the wheel's middle, split onto two lines as
the game does (at the first '-' or space). Anything else puts the row's name back. Settings
`wheel_name_x` / `wheel_name_y` move it.

Still open: the blue tint on every custom slot when an upgraded look is bound.
- 0.19.1: the wheel sits left of the middle (user's screenshot: the game writes "Lancer" centred at 94, 206 and "200/200" at 95, 245 in 512x448 units). The custom name goes there, with the weapon's own ammo under it.
- 0.19.2: 0.19.0/0.19.1 read the hovered slot from 0x1B1900, which only changes when the pointer moves, so a reopened wheel kept the game's name, and the overlay only drew in the menu phase. Now the hover is HUD element 3's +0x74 while its fade (+0x70) is 1..8 (g_hud_elements relocated 0x255330, as EQS's native_wheel_visible), paused or not, and the name is drawn in both overlay phases.

### 0.20.0 (18 Dec): no upgraded tint on every custom slot

With an upgraded look bound (test-b: row 82, Gravity Bomb level 8), every custom wheel slot was drawn
blue. The game colours an item's icon by its row's version byte (+0x04): decomp
`shop_choose_item_colors` (00336A78-g16.c) picks `g_item_level_colors[row.level]`, by item id, so all
item-33 slots take row 33's version, which is the bound look's. The colour can't differ per slot
while they share an id, so while the wheel is shown (HUD element 3, as 0.19.2) row 33's version is
set to 0 and put back when it closes: every custom slot is drawn in the base colour. Log: `wheel
open: custom slots drawn in the base colour (row 33 version N -> 0)`.

Not verified yet: that the gameplay wheel uses the same colour function as the editor ring and the
Weapons grid (the decomp shows it for those two).
- 0.20.1: after a choice the wheel fades out while its HUD record already reads closed, so 0.20.0 put row 33's version back too early and the icons flashed the bound look's colour. Now the wheel counts as open until its fade reaches 0. User: the Lobber-look weapon should keep its own upgraded colour; not possible per slot while all custom slots share item 33 (would need the overlay to redraw those icons).
- Decided (user, 18 Dec): custom wheel slots stay in the base colour for now; per-slot level colours (overlay-drawn wheel icons) is a later polish job.
