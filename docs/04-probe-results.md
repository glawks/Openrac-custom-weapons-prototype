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
- Still to collect: Oozla, Endako and Barlow level rows; the Barlow `Item_Give(48)`; vendor, death, save/load and flight events.
