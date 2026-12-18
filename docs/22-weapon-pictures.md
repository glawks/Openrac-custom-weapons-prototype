# 22. Each weapon's own picture on the Weapons screen

User (18 Dec): the base game shows a picture of each weapon (top right of the Weapons screen); mods
should give their own. Test pictures from the user: `assets/weapon-pictures/blaster.png`,
`test-rifle.png`, `test-lobber.png`.

## What the game does (decomp, NTSC v1.01)

- `UpdateItemGridMenu` sets `g_selected_item_material` (0x1ADB10) to the cursor item's row +0x06.
  So every custom weapon shows its look's picture (row 33 is a copy of the look's row).
- The picture comes from disc through a `MenuStream` (`UpdateMenuPreviewTexture`, func_002D9DA0):
  +0x30 entries {sector, count}, +0x34 flags (1: the index is +0x58 `fixed`), +0x44 state (0/2
  idle, 1/3 reading), +0x48 buffer, +0x50 the index loaded. When a read ends it uploads the buffer's
  8-bit picture {+8 width, +0xC height, +0x20 a 256-colour RGBA palette, +0x420 pixels} with
  `register_8bit_texture` (func_00294D80) into `g_map_overlay_state` (0x1C4FA0) +0x24C (CLUT
  block) and +0x250 (image block); its TEX0 is kept at +0x268.
- The Weapons screen's stream is thought to be D_00259C78 (its +0x44/+0x50 are compared with the
  material by the page's input handler). The port already swaps these uploads for sharper pictures
  from texture packs ("the upload at block 0x3324 drawn from a sharper picture (1536x768)").

## Plan (after the probe)

1. Probe (0.38.0, setting `picture_probe`, read only): log the candidate streams and the overlay
   state on change, and save each picture it sees as a .ppm (size and palette confirmed by eye).
2. Build: `orw_weapon_desc` gets `menu_picture` (a PNG in the weapon mod's folder). The framework
   makes an 8-bit copy at the game's size (256 colours) and, while that weapon is under the
   cursor on page 2 and the stream has the look's picture loaded, writes it into the buffer and
   uploads it again with `register_8bit_texture` to the same blocks. The full-size PNG is given
   to the port with `sharp_cells` (SDK 1.36), keyed by the 8-bit copy's colours, so it shows sharp.
3. Risks: the stock picture may show for the frames the read takes; the buffer may be reused
   between screens; `register_8bit_texture` from a mod tick must run where the game's own does
   (pause frame). The probe answers the first two.
