# 19. Custom weapons in the vendor (plan, 18 Dec 2026)

Goal: custom weapons can be bought at the game's vendor, with bolts, like stock weapons, and their ammo bought there too. No change to the game's own vendor list.

## Why a separate page

The vendor draws each entry from its item's row, and every custom weapon shows as item 33. Putting 33 in the vendor list would make every custom entry look like the bound weapon. That is the same problem the Weapons screen had (docs/18), so the plan is the same: a page of our own, drawn with the overlay. Row 33 stays inactive (+0x00 = 0), which keeps it out of the game's list.

## What is known (from the user's Vendor-Buy-All, NTSC-U v1.01)

- Game state 0x1A8BB0 is 5 at a vendor.
- The vendor's state is at relocated 0x21F240:
  - +0x80 is the cursor and +0x84 the purchase dialog (0 none);
  - +0x140 holds the entries, 0x18 bytes each (item s32 +0, kind s32 +4; kind 1 is ammo);
  - +0x740 is the entry count, at most 64;
  - +0x28 is the owner the vendor's sounds are played for.
- Vendor sounds: func_002E5CF8(sound, 17, owner). 7 is the purchase sound and 2 the refusal.
- `mod.bolts()` reads and changes bolts and keeps the game's own balance in step.

## Steps (each tested before the next)

1. **Probe (openrac-weapons 0.23.0, read-only).** Log the vendor's cursor, dialog, entries and count, which state words change (to find a tab or page field and the panel's position), and the buttons pressed. This answers: does the vendor use R2/L2 natively, is there a tab field, and where is the panel?
2. **Price field.** Add `price` (bolts) at the end of `orw_weapon_desc`, allowed by the v1 rule (a size check tells old mods apart). 0 means "not sold": that weapon stays a pickup or reward only.
3. **Vendor page.** R2 (or whatever button the probe shows is free) swaps to a page of custom weapons drawn with the overlay: icon, name, description, price, owned or not. Cross on an unowned weapon takes the bolts and grants it (the service's `grant`), with the purchase sound. On an owned one it buys ammo at `ammo_price`. Not enough bolts gives the refusal sound. L2 or leaving the vendor goes back.
4. **Later:** PAL and v2.00 addresses (Vendor-Buy-All already has the PAL ones).

## Risks

1. The vendor may already use R2/L2 or L1/R1 for its own tabs. The probe tells us.
2. The game's vendor cursor and Cross must be kept from acting on the stock list while our page is shown. The approach is the one used on the Weapons screen: mask Cross in the pad callback while the page is up.
3. The panel position is unknown until the probe or a screenshot shows it.

## Probe test (0.23.0, NTSC-U)

1. Build and start. The setting "Log the vendor screen" is on by default.
2. Walk to a vendor and open it.
3. Move the cursor a few rows, then press each of L1, R1, L2, R2 once, and open and cancel one purchase.
4. Leave the vendor, take a screenshot of the vendor screen if you can, and send the log.

## Probe results (0.23.0, NTSC-U, 18 Dec, Oozla vendor)

- The vendor is a carousel along the bottom: 8 entries here, 2 ammo (kind 1: items 30 and 42) then 6 weapons (kind 0). Entry +8 is a moby class (0x5D2...), +12 is 0xCDB for all.
- The cursor (+0x80) moves with the d-pad: Right is pad bit 0x0020, Left 0x0080. +0x70 follows the cursor once its slide ends, +0x90/+0x94/+0x98/+0x6C animate the slide, +0x04 and +0x64 count frames.
- **L1, R1, L2 and R2 do nothing at the vendor**: no state word changed when they were pressed. Triangle (0x1000) leaves. Risk 1 is cleared, so R2/L2 can switch to the custom page as on the Weapons screen.
- No purchase dialog was opened in this run, so +0x84 stayed 0.
- Layout from the 2560x1440 screenshot, in 512x448 units: the selected carousel icon is centred at about (256.6, 379.6), with icons 41 apart; the name panel at (256.6, 303); the description bar at y 78; the "Cost:" line at y 234, under the weapon's 3D model in the middle panel. The bolts counter is top right.

## Next (needs approval)

Vendor page step: `price` at the end of `orw_weapon_desc`; R2 shows the custom page and L2 goes back. While it is shown, Left/Right and Cross are kept from the game. The overlay covers the native name, cost, description and carousel with its own, and shows the weapon's icon large in place of the 3D model. Cross buys it (or its ammo when owned), with the vendor's own purchase and refusal sounds.

## Vendor page (openrac-weapons 0.24.0, approved 18 Dec)

- `orw_weapon_desc` gains `reserved0` and then `price` at its end. `reserved0` covers the first release's tail padding: its sizeof (184) already counted 4 bytes past `model_rotation`, which old mods leave unset, so `price` starts at 184 and is only read when `size` reaches 188. Old mods (the Blaster example) keep registering, and their weapons are not sold.
- `vendor_page.hpp`: R2 at an open vendor (no purchase dialog) shows the custom page, and L2 goes back. The page lists weapons with a price that are not owned, and owned weapons with an `ammo_price` (their ammo). While it is shown, Left/Right move our cursor and Cross buys; the game gets none of the three. Bolts go through `mod.bolts()`, the weapon through `Registry::grant`, ammo through `Registry::buy_ammo`. Sounds are the vendor's own (7 bought, 2 refused).
- The overlay covers the vendor's description bar, middle panel, name panel and carousel with the panel blue, and draws ours: name and description at the top, the icon large with "Cost: N" (red when unaffordable) or the ammo line, the name, and a carousel with the selected weapon centred in a yellow box. Places are from the probe's screenshot.
- Test weapons: Test Rifle 5,000 bolts, Test Lobber 15,000 bolts. The vendor probe is now off by default.

### Test (NTSC-U)

1. In the OpenRAC menu, tab Custom weapons, use "Take Test Rifle away" (not while it is in hand), then open a vendor. "Custom weapons > R2" shows at the top.
2. Press R2. Check that the page covers the vendor's own name, model and carousel (send a screenshot), and that Left/Right move between custom weapons.
3. Press Cross with too few bolts (refusal sound), then with enough: bolts go down and the weapon is owned.
4. On an owned weapon with ammo missing, Cross fills its ammo.
5. L2 goes back to the vendor's own page, and buying a stock weapon still works.

## Decision (18 Dec): custom weapons in the vendor's own list

The 0.24.0 overlay page worked but looked messy (the overlay's font, square patches over angled panels, a blurry icon). The user chose to go native: put custom weapons in the vendor's own list, using the SDK's vendor hooks (Vendor_BuildList adds entries, Vendor_Price, Text_ById with the port's text slots 0x7F10.., Item_VersionColor and Vendor_DrawList to tell which entry is drawn, Vendor_Preview, Item_Give for the purchase). Probe first.

### Hook probe (0.25.0, read-only)

Setting `vendor_probe` (on). Each hook calls its original and logs: the list as built (item, kind, class, price text, marked, upgrade), the price asked for the entry under the cursor, the order of colour and text calls in one list draw, every text id the vendor asks for with its string, the preview (cursor, class, preview objects) and any Item_Give while the vendor is open.

Test: open a vendor, move over every entry, open a weapon's purchase dialog and cancel it, buy something cheap (ammo is fine), leave, send the log.

### Hook probe results (0.25.0, NTSC-U, 18 Dec)

- Entries are `{item, kind, class, price text, marked, upgrade}`: class is the preview model (the Lancer's 1490, the Gravity Bomb's 3299, Chopper 2169, ...), price text is 3291 for all.
- The name is `Text_ById(row name id)` (Pulse Rifle 2684), the description another id (12211: "\x??Pulse Rifle\x??: Zoom in on ..."), "Cost:" 4430, "Ammo" 11721 (the label of ammo entries), Exit 11599, Buy 4389, Back 4388, "How many?" 4391, "You're maxed out!" 4390, "THANK YOU" 11723.
- `Vendor_Price` gives the cursor entry's price as the cursor moves (Pulse Rifle 20000, Seeker Gun 5000, ...).
- `Vendor_DrawList` asks `Item_VersionColor` once per entry from cursor-5 to cursor+6 that exists (8 calls at cursor 4 of 8, 6 at cursor 7, 7 at cursor 0), and `Text_ById(11721)` after an ammo entry's colour.
- `Vendor_Preview` runs as the cursor moves, with the entry's class.
- Buying ammo did not call `Item_Give`. `BuildList` runs again after the purchase.

## Native vendor (openrac-weapons 0.26.0)

`vendor_native.hpp` replaces the 0.24.0 overlay page (removed with the vendor probe):

- `Vendor_BuildList`: after the game's list, each custom weapon with a price and not owned is added as item 33, kind 0, its look's class, the game's price text.
- `Vendor_Price`: our entry under the cursor costs its price.
- `Text_ById`: while our entry is under the cursor, row 33's name id (+0x48) and description id (+0x42) give our name and "name: description" (with the colour codes the game's descriptions use, learnt from them), written to the port's text slots 0x7F10 and 0x7F11.
- `Vendor_DrawList` + `Item_VersionColor`: row 33's icon (u16 +0x3C) is set to each of our entries' own as its colour is asked, and put back after the draw.
- `Item_Give(33)` while our entry is under the cursor is the purchase: the framework grants the weapon and the game's give is skipped. The game has already taken the bolts.
- Setting `vendor_shop` (on). Ammo for owned custom weapons at the vendor is a later step.

Unknowns the test answers: does the vendor show and sell an entry whose row 33 is inactive (+0x00 = 0); is the icon read before or after the colour is asked (if after the wrong entry gets it, an off-by-one); does the purchase go through Item_Give for item 33.

### Test (NTSC-U)

1. Take Test Rifle away in the OpenRAC menu (Custom weapons tab), and have at least 5,000 bolts.
2. Open a vendor. Scroll to the end: Test Rifle (and Test Lobber and the Blaster 0.3.0 if not owned) should be there with their own icons, the Lancer or Gravity Bomb model, their name, description and price.
3. Buy Test Rifle. Bolts go down, it leaves the list, and it is owned (put it in hand).
4. Send the log and a screenshot of one of our entries.

### Run 1 (0.26.0, 18 Dec): entries, names, prices and models show

Test Rifle and Test Lobber appear at the end of the list with their names, prices and look models. Two faults:
- Both showed the bound weapon's icon. `DrawVendorItemSelectList` (decomp 002F9C80.c) reads an entry's icon before it asks its colour, so 0.26.0 set each icon one entry too late. 0.26.1 sets the first entry's icon before the draw and the next entry's at each colour call.
- The description bar was empty. The preview's text is the record's `text` at +0x46 (decomp PreviewInfo), not +0x42. Fixed in 0.26.1.
Buying needs more bolts than the save has; not tested yet.

### Run 2 (0.26.0, 18 Dec): buying works

With bolts added, both Test Rifle (5,000) and Test Lobber (15,000) were bought. Log: `vendor: bought openrac-weapons/test-a: ok`, bolts 90,000 to 85,000, the entry left the list (Test Lobber moved up to index 8), then `vendor: bought openrac-weapons/test-b: ok`. After each purchase the game calls `Item_Equip(33)`, so the bought weapon goes into hand as with a stock purchase. The purchase path through `Item_Give(33)` is confirmed. Still to check on 0.26.1: each entry's own icon and the description bar.

### Run 3 (0.26.1, 18 Dec): PASS

Test Rifle shows its own icon in the carousel, the description bar scrolls its text ("Phase 4 test: Lancer look, fast s…"), with the name, the Lancer model and the 5,000 price. Native vendor entries for custom weapons are complete on NTSC-U. Next (needs approval): ammo for owned custom weapons.

## Step 2 plan: ammo for owned custom weapons (proposed, 18 Dec)

How the game sells ammo (decomp `VendorPurchaseDialogUpdate`, 002F5220-purchase.c; PAL 002F9898-sw.c is the same):
- An ammo entry is kind 1. Its price per round is the item's record `+0x88` (u16) and its cap `+0x8E` (u16), both read through `record_of[item]`, so for item 33 they come from row 33. The ammo held is `g_item_ammo_counts[item]`.
- The "How many?" dialog counts up to min(bolts / price, cap - ammo). On Buy the game calls the add-ammo function (`func_0026F740` in NTSC v1.01, an 8-byte jump into level code; there is no SDK hook for it) with the count. It returns the rounds that did not fit, and only the rounds that fit are paid for. Then it rebuilds the list (`Vendor_BuildList`) and plays the purchase sound. `Item_Give` is not called.

Design (vendor_native.hpp, NTSC-U only like step 1):
1. `Vendor_BuildList`: after the game's entries, add one kind 1 entry for item 33 per owned custom weapon that has `ammo_price > 0` and `max_ammo > 0`, placed after the game's last ammo entry so it sits with the other ammo. Our weapon entries stay at the end.
2. While one of our ammo entries is under the cursor, row 33 is made to describe that weapon: `+0x88` its ammo price, `+0x8E` its max ammo, and ammo[33] its ammo. The name, description and icon come from the step 1 code. Ammo sync is paused for this time so the framework does not write the bound weapon's ammo back over it.
3. The purchase: in the `Vendor_BuildList` call that follows it, ammo[33] has grown. The rise is credited to that weapon with `registry.set_ammo`. Then row 33 and ammo[33] are put back to the bound weapon's values.
4. Leaving our entry or closing the vendor puts row 33 and ammo[33] back.

Risks the first test answers:
- The add-ammo function may refuse item 33 because the row is inactive or 33 is not owned. In that case it returns every round as not fitting, no bolts are taken, and nothing is gained. It is harmless, but we would then need another way in (for example owning 33 for the moment of the purchase).
- The ammo list may draw an ammo overlay icon and the "Ammo" label from fields we have not looked at yet. This is cosmetic.
- If the bought weapon is not the bound one, ammo[33] briefly holds the wrong weapon's ammo while the vendor is open. The HUD is hidden in the vendor, and it is restored when the vendor closes.

Version: openrac-weapons 0.27.0. Setting: `vendor_shop` covers it.

### Built: 0.27.0 (approved 18 Dec)

As planned. `vendor_native.hpp` adds the ammo entries in `build`, credits bought rounds in `before_build` (before the game's rebuild), and shows a weapon's ammo in row 33 from `update` (each tick and before each list draw). `ProxyBackend` gained `proxy_ammo`, `set_proxy_ammo` and `pause_ammo_sync`. Weapon entries' price and purchase are now limited to kind 0 entries.

### Test (NTSC-U)

1. Own Test Rifle (10 bolts a round, cap 120 at level 1) and fire some shots so it is not full.
2. Open a vendor. After the game's ammo entries there should be Test Rifle's ammo entry (and Test Lobber's and the Blaster's, if owned and priced).
3. On it, Buy: the "How many?" dialog should count up to the rounds missing; buy them.
4. Check that bolts drop by 10 a round, and that the Rifle's ammo in the menu, wheel or HUD is full once you leave.
5. Send the log (lines starting `vendor:`). A line like `vendor: ammo for openrac-weapons/test-a: 80 -> 120 (ok)` is the purchase.

### Run 4 (0.27.0, 18 Dec): ammo PASS

Ammo entries for Test Rifle and Test Lobber appear after the game's ammo entries, named "<weapon>-Ammo". Log: `vendor: ammo for openrac-weapons/test-a: 110 -> 120 (ok)` (bolts 30,240 to 30,140, 10 a round) and `test-b: 19 -> 20 (ok)` (100 a round). The game shows "You're maxed out!" when full. The game takes the add for item 33 without trouble.
- Both custom icons took the bound weapon's colour (blue after Test Lobber at level 3 was bound). The draw reads the row's version byte (+0x04) after the icon and before the colour call, so 0.27.1 sets it one ahead with the icon, from each weapon's look row.
- The Blaster was not in the list: the log shows racrl-blaster 0.2.0, which has no price. Blaster 0.3.0 (blaster-example main) sets price 2500 and ammo price 5.

### Run 5 (0.27.1 + Blaster 0.3.0, 18 Dec)

The Blaster is listed at 2,500 and can be bought, and so can its ammo. Its preview shows the Gravity Bomb, because the entry's class is its look's (3299). Test Rifle and Test Lobber show the Lancer and the Gravity Bomb for the same reason.

## Step 3 proposal: a custom weapon's own model in the preview

- SDK 1.33+: `model_create(mod, glb)` makes a model from a .glb in the calling mod's folder, and `moby_model_class(class, OPENRAC_MODEL_MENU, m)` draws a class's menu pictures (the vendor preview included) with it. `m->model = -1` takes it off.
- The framework would set that override on the look's class only while one of our entries is under the cursor, and take it off when the cursor leaves or the vendor closes, so stock entries keep their own models.
- The model: a weapon's `model_game`/`model_source` is already copied into the framework's folder (phase 4b), but the framework then also draws it in the hand. The Blaster draws its own hand model, so it passes none. Proposal: append `menu_model_game` and `menu_model_source` to `orw_weapon_desc` (service v1 stays compatible), used only for menus. Blaster 0.3.1 would pass RaC1's `level_00/mobys/moby_168.glb`.
- Risks: the mesh's scale and turn in the preview are unknown (the matrix in `openrac_moby_model` corrects them; tuning settings first). Another mod's override of the same class and scope answers TAKEN, in which case we keep the look's model.

### Built: 0.28.0 (approved 18 Dec) + Blaster 0.3.1 (blaster-example PR 3)

- `orw_weapon_desc` gains `menu_model_game`, `menu_model_source`, `menu_model_scale`, `menu_model_offset[3]` and `menu_model_rotation[3]` after `price` (read only when `size` covers them). A weapon with `model_*` and no `menu_model_*` uses its hand model.
- `Vendor::preview` (each tick and before each list draw): while a weapon entry of ours with a menu model is under the cursor, `moby_model_class(look class, OPENRAC_MODEL_MENU, model_create(menu_model), matrix)`; the override is taken off (model -1) when the cursor leaves or the vendor closes. Log: `vendor: preview of <id> drawn with <glb> on class <n>`.
- Setting `vendor_model_scale` (1.0) multiplies the scale; it applies the next time the cursor reaches the entry.

Test: install both, open a vendor with the Blaster not owned, move to it. The preview should be RaC1's Blaster. If it is too big, too small or turned, say how and tune `vendor_model_scale`.

### Run 6 (0.28.0 + Blaster 0.3.1, 18 Dec)

The preview shows RaC1's Blaster. At scale 1 it is tiny; `vendor_model_scale` 4 looks about right. It is not upright. 0.28.1 adds `vendor_model_turn_x/y/z` (degrees, added to the weapon's own turn); the scale and turns now apply at once while the entry is shown, and the log line gives the values used. Once found, they go into the Blaster's `menu_model_scale`/`menu_model_rotation`.

### Run 7 (0.28.1, 18 Dec): upright, but it orbits

Upright at size 4, turn X -45, Y -90, Z 0. Stock previews spin on the spot, ours in a wide circle: the RaC1 mesh's origin is its grip (the hand's attach point), not its middle. 0.28.2 reads the middle of the .glb's vertices (the min/max of its 3-number accessors; node transforms not applied) at registration and moves it to the moby's origin after the turn and scale. Blaster 0.3.2 bakes in scale 4 and turn (-45, -90, 0), so the tuning settings go back to 1 and 0.

### Run 8 (0.28.2 + Blaster 0.3.2, 18 Dec): still orbits

Upright and the right size, but it still spins in a wide circle. Log: centre found (1.18, -1.82, -0.08) in mesh units. The vendor's weapon preview is not the object-preview sequence (that one adds a turning offset, `g_preview_basis_scale_a/b`, to spin grip-origin models on the spot); the vendor loads a disc model per entry (`load_start_disc_entry_by_id(resource)`), and how it places it each frame is not traced yet. 0.28.3 adds live `vendor_model_shift_x/y/z` (game units, after the turn) to find the spin point by eye; the log prints the offset used, to be baked into the Blaster's `menu_model_offset`.

### Root cause of the orbit (18 Dec) and 0.29.0

Vanilla (level code `L00_00374C18`, the vendor's preview update, each frame for the preview moby):
1. Position from the item's pose (`g_preview_pose_table[item]`, `BindVendorPreviewModel` `L00_0037A2E8`) in camera space; scale = class scale (`cls+0x24`) times the pose's; Z rotation (`+0xF8`) advanced a little (the turntable).
2. `func_002A0F48` rebuilds the matrix from the angles and puts the world centre of the **class's bounding sphere** for the current animation frame (`*(cls + 0x48 + frame*4)`, scaled by the moby's scale, in 1/1024 units) at moby `+0x00`.
3. The moby is moved by `position - sphere centre` and rebuilt, so the sphere's centre stays on the pivot: vanilla models spin about their class's sphere centre, not their origin.

Ours: `moby_model_class` only replaces the mesh drawn. Step 3 still uses the borrowed class's (3299) sphere, so the game holds the Gravity Bomb's centre still and our mesh, whose middle is elsewhere, circles it. 0.28.2 put our middle on the moby origin, which is not the pivot; 0.28.3's shift sliders were an arbitrary offset and are removed.

0.29.0: while our entry is shown and the vendor has bound its preview moby (`state+0x88`), `Vendor::pivot` reads the moby (`state+0x2C`), its class (`+0x24`) and the sphere for its frame (`+0x42`), and the override's matrix puts the mesh's middle (from the .glb) at sphere.xyz / 1024 in model space. The game's own correction then holds our middle still, as for a stock weapon. The override is reapplied when that point changes (a new entry bound, an animated class's frame).

### Run 9 (0.29.0): spins on the spot; sits too low. 0.29.1

Rotation now matches vanilla. Height: `BindVendorPreviewModel` (L00_0037A2E8) places the preview from `g_preview_pose_table[entry item]` (L00_0028D900, 64 bytes an item: rotation, position (w = size), then the upgraded version's pair, picked by the item row's +0x04). Our entries are item 33, which has no tuned pose, so the preview sat where item 33's row put it. 0.29.1 writes the look item's pose (first pair, into both halves) into row 33 while one of our weapon entries is under the cursor, and puts row 33 back when it leaves, so the preview gets the place, size and first turn a stock entry of the look weapon gets. The log prints both poses. The pose's size may differ from item 33's, so `menu_model_scale` (tuned to 4 against item 33's pose) may need tuning again.

### Run 10 (0.29.1): pose read from the wrong place. 0.29.2

The log showed item 42's "pose" as place (0, 0.008, 0), size 0.008 and item 33's as NaN: `g_preview_pose_table` is a level-program global (`D_L00_0028D900`), which needs `relocate_level(0, ...)`; `relocate` (executable globals) gave another address. 0.29.2 uses `relocate_level`. (0.29.1 wrote item 42's bytes over 64 bytes at that other address while our entry was shown and put them back after.)

### Run 11 (0.29.2): poses read right; higher but tilted. 0.29.3

Log: item 42's pose place (-10, 0.2, 2.4) size 2.4; item 33's own place (-10, -0.1, 2.5) size 3.6. So item 33 does have a usable pose; the gun covered the text mostly because of item 33's bigger size (3.6 against the Gravity Bomb's 2.4). Copying the whole look pose also brought the Gravity Bomb's first turn, which is posed for its own model and tilted ours. 0.29.3 copies only the look's place and size; the turn stays item 33's (the one the Blaster's menu_model_rotation was tuned against).

### Run 12 (0.29.3 + Blaster 0.3.2, 18 Dec): PASS

The Blaster's preview is upright, spins on the spot and sits clear of the Cost line, at the Gravity Bomb's place and size. Vendor step 3 (own model in the preview) is done on NTSC-U. Offered next: automatic size (fit the mesh to the borrowed class's bounding sphere) so authors only give a turn.

### Height, separately from the pivot: 0.30.0 (18 Dec)

User: the Blaster is not centred vertically the way vanilla weapons are; compare visual centres, keep pivot and placement separate.

Findings:
- The port draws a mod model "rigid, as stored" (skinned meshes in bind pose, vertices as stored: `scene/level.cpp` `add_node`), so our .glb's POSITION bounds are its drawn bounds; the exporter writes min/max only on POSITION (`extractor/gltf.py`), so `glb_centre` is the drawn box's middle.
- A stock preview is the class's own mesh (the port draws class 3299 from `moby_3299.glb`), drawn about the moby; the game holds the class's **sphere** centre on the pivot. Nothing says a stock mesh's middle is its sphere centre, so the stock weapon's visual middle can sit above or below the pivot. 0.29.x put our middle exactly on the pivot, so heights differ by (stock middle - sphere centre).

0.30.0: the framework (now reading `rac2` data too) finds the look class's own mesh, `port/<version>/level_NN/mobys/moby_<class>.glb`, once per class, and takes its middle. Ours keeps the pivot across (x, y: no orbit) and takes the stock mesh's middle for height (model z, the spin axis: a shift along it cannot make it orbit). So it sits as high as the stock model of its look. Log: `vendor: stock mesh of class ... middle ...` and the preview line's `place` and `stock mesh middle`. Not found: height stays the pivot's.

Run 13 (0.30.0): the stock mesh is found (class 3299, middle (4.01, -9.67, -3.41)), but the Blaster overlaps the Cost line again. Pivots logged (3.09, -8.66, 0.002) and (6.38, -11.12, 0.011).

### Size and height, worked out: 0.31.0 (18 Dec)

User's questions, answered:
1. `menu_model_scale` does not replace the pose size, it multiplies it: drawn size = class scale (cls+0x24) x pose size (2.4, the Gravity Bomb's, copied into row 33) x our matrix scale (4 x `vendor_model_scale`). The 4 was found by eye against item 33's own size 3.6 and is not tied to the stock mesh.
2. Yes, 0.30.0 moved it too low. `UpdatePurchaseMenuAndPreview` (L00_00374C18) corrects only the moby's world x and y (`+0x10`, `+0x14`) by the sphere centre, never z: the height is the place plus the mesh as its turn stands it up. The Gravity Bomb's own pose turn tilts its mesh, so its model z (-3.41) is not its height on screen. 0.30.0 used that model z directly in our (differently turned) model space.
3. Yes, independently:
   - Height: up in model space = the third component of the three axis rows that `euler_rotation_basis` (func_002833F0) builds from a turn (moby +0xC0/+0xD0/+0xE0 are the images of model x, y, z). The framework lets the game build them on the preview moby for the live turn and for the look item's own pose turn (spin left at 0), then puts the 64 bytes back. The stock weapon's middle is `dot(up_look, stock middle)` above the place; ours slides from the pivot along the spin axis (`up_live`, so it still cannot orbit) by `t = dot(up_look, stock middle) - dot(up_live, pivot)`.
   - Size: stock mesh box diagonal / our mesh box diagonal, times `vendor_model_scale` (1 by default). The weapon's `menu_model_scale` is used only when the stock mesh is not found.
   - Pivot fix (0.29.0) and the stock mesh measurement (0.30.0) are kept.

Log: `vendor: euler_rotation_basis found`, `vendor: up in model space: as drawn ... ; item 42's own ...`, `vendor: stock mesh ... size ...`, and the preview line's `lift`, `own size`, `fitted scale`. Not found: height = pivot, scale = the weapon's own.

Run 14 (0.31.0): PASS. The Blaster sits centred and sized like the stock weapon, clear of the Cost line, and spins on the spot.
