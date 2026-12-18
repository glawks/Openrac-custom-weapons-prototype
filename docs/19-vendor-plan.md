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
