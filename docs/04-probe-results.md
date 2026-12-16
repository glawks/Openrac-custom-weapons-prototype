# Probe results (runtime data for Phase 1)

Logs from `openrac-weapons-id-probe` 0.1.0, sent by glawks. Each run is added here as it arrives.

## Run 1: NTSC-U v1.01, first boot to first control on Aranos (level 0)

Other mods loaded: godmode 0.2.0 (hooks take_damage, take_ammo, post_hit, player.update). keyboard-mouse is built in.
That doesn't matter here, because no candidate id took ammo.

### Events
- Front end (level -1): `Item_Give(47)`; owned/new flags set for 6 and 47; equip[2]=47. These are cleared again when the new game starts.
- New game (level 0): `Item_Give(47)` again; 6 and 47 owned. This matches Phase 1 (6 and 47 are already ruled out).
- No give, equip, ammo, level-up or upgrade event touched 1, 11, 33, 35 or 40.

### Level 0 record rows (table at 0x262570)
| id | exists | slot | class | icon | text | other non-zero data |
|---|---|---|---|---|---|---|
| 1 | 0 | 3 | 601 | 0 | 0 | +0x10=5, +0x20=1; otherwise default tail |
| 11 | 0 | 0 | 849 | 0 | 0 | damage 2.0, price 2000, +0x28=0x33, +0x30..0x34=-1, +0x38=1, +0x90=10000; **row 119 links to it** |
| 33 | 0 | 0 | 2076 | 0 | 0 | damage 3.0, price 1000, ammo price 1000, +0x28=0x36, +0x30=0x46, +0x40=3, +0x48=0x0A55 |
| 35 | 0 | 1 | 2080 | 0 | 0 | price 1000, +0x10=2, +0x14/+0x18 class 2080, +0x40=5 |
| 40 | 0 | 0 | 2653 | **0xEA7E** | 0 | step 10000, damage 1.0, price 1000, +0x40=0x32 |

References for comparison: 10 (wrench), 12, 30 and 42 have exists=1 and full icon/text/ammo data.

### Mapping table (0x268D90 at level 0)
16 entries: 22 23 24 26 27 28 29 30 31 32 41 42 43 45 37 25. **No candidate is in it.**

### Notes
- None of the five candidates has an icon or text in level 0, so a proxy must supply its own presentation.
- 40's icon is 0xEA7E. EQS hides items with that icon, so a proxy on 40 would need its icon written or would stay invisible in EQS.
- 11 has template weapon data and an upgrade row (119) pointing back at it. It looks like a cut weapon, which makes it a weaker choice than 1, 33 or 35 until the other levels are checked.
- Run 2 below covers the remaining levels.

## Run 2: NTSC-U v1.01, Aranos through Endako (save edited to add the RYNO II, id 44)

Levels loaded, in order: 0 (Aranos), 1 (Oozla), 25 (space), 2 (Maktar), 26 (space), 2, 4 (Barlow), 3 (Endako), 4, 3.
Vendor purchases on Oozla, Maktar and Barlow. godmode (infinite ammo) was on.

### Results
- **The candidate rows are byte-for-byte identical in all seven levels' record tables.** The same is true of the reference rows (10, 12, 30, 42). The rows for 1, 11, 33, 35 and 40 never vary by level.
- **The mapping table is the same 16 entries in every level, and it never holds a candidate.**
- **Links into candidate rows are the same in every level:** row 56 to 6, and row 119 to 11.
- `Item_Give(48)` was logged on Barlow at tick 97483, and owned[48] went 0 to 1. The hooks work, and 48 is confirmed unsafe at runtime too.
- Item 0's XP rose from 0 to 892 during play while it stayed unowned. This confirms it is an experience sink, which is why it is unsafe.
- The hand drops to item 0 in vendors, cutscenes, the ship and level loads. Item 0 therefore means "empty hand", which is a second reason 0 can't be used.
- **No give, equip, ammo, level-up, upgrade, owned, new, row, ammo, XP, mod or equip-slot change ever touched 1, 11, 33, 35 or 40** across about 118,000 ticks, including vendor purchases.

### Row slot field
Rows with slot 0 are the weapons (10, 12, 30, 34, 42). 47 and 48 have slot 2 (helmets), 52 has slot 1 (boots) and 6 has slot 4.
Among the candidates, **11, 33 and 40 have slot 0**, **35 has slot 1** (the same as boots) and **1 has slot 3**.
Before choosing between them, Phase 3 must check how the game reads the slot field.

### Status
NTSC-U v1.01: 1, 11, 33, 35 and 40 pass the runtime check. PAL and NTSC-U v2.00 have not been probed yet.

## Run 3: PAL, new game, then levels 1 to 4 by debug warp, and a vendor visit

- **Start.** `Item_Give(47)` in the front end and at the new game, and 6 and 47 owned: the same as NTSC-U.
- **Rows.** The candidate rows 0, 1, 11, 15, 33, 34, 35, 40 and 52 are **byte-for-byte the same as on NTSC-U**, and the same on every level.
  - The rows that differ (6, 12, 30, 42, 47, 48) differ only at +0x40..0x43, the text ids. PAL's strings are numbered differently.
- **Mapping table.** Same 16 entries as NTSC-U, with no candidate in it.
- **Links.** Same as NTSC-U: row 56 to 6, and row 119 to 11.
- **Events.** Nothing touched 1, 11, 33, 35 or 40.

**PAL: 1, 11, 33, 35 and 40 pass the runtime check.** openrac-weapons 0.3.4 turns the prototype on for PAL.

## Run 4: NTSC-U v2.00, new game, then levels 1 to 4 by debug warp, and a vendor visit

- **Start.** Same as the other discs: `Item_Give(47)`, and 6 and 47 owned.
- **Rows.** 0, 1, 11, 15, 34, 35 and 40 are byte-for-byte the same as v1.01.
  - Every other row differs only in two u16 fields, +0x08 and +0x48, which are shifted by a constant 0x286A (for example 0x0A54 becomes 0x32BE). The text ids at +0x42 differ too.
  - Row 33 differs only at +0x48 (0x0A55 becomes 0x32BF), the same shift. These look like asset or texture handles that v2.00 numbers differently.
  - The backend copies the presentation row of the disc it is running on, so the shift needs nothing extra.
- **Mapping table and links.** Same as the other discs, with no candidate in the table.
- **Events.** Nothing touched 1, 11, 33, 35 or 40.

**NTSC-U v2.00: 1, 11, 33, 35 and 40 pass.** Phase 1 is now complete on all three discs. 0.3.4 turns the prototype on for all three.
