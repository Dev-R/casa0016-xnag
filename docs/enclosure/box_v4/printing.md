# Printing the box (v4) on a Prusa printer

The two STL files are in mm and already lie the right way up, so drag them onto the plate without rotating them.

| File | Lies on | Size (mm) |
| ---- | ---- | ---- |
| xnag-v4-lid.stl | its front face (the engraved side) | 105 x 75 x 36.1 |
| xnag-v4-base.stl | its back face (the magnet side) | 105 x 76.5 x 65 |

## PrusaSlicer settings

- Printer: your Prusa model, 0.4 mm nozzle
- Filament: Prusament PETG (or Generic PETG)
- Colour: white or natural PETG for the lid, because the light bar shines through a 0.6 mm printed skin and black would block it. The base can be any colour.
- Print settings: 0.20 mm QUALITY
- Perimeters: 3 (this makes the 2 mm walls solid)
- Infill: 15 %, gyroid
- Supports: none. The overhangs are 45 degree slopes or short bridges, which PETG prints cleanly.
- Brim: none
- Sheet: satin or textured PEI gives a matte front with no glue. On a smooth PEI sheet, put down a layer of glue stick first, because PETG can stick too hard and tear the sheet.

## Order

1. Print the lid first, because it is the smaller print, and test the fits:
   - The button goes through the hole and the nut tightens.
   - The OLED glass drops between the four corner stops, pin edge at the top.
   - The NeoPixel stick lies in its slot.
2. Print the base. Check that the lid pushes on and the board sits on its four pads.
3. Glue the four 10 x 3 mm magnets into the back pockets, flush with the back, using superglue or epoxy.

PETG is fine up to about 70 C. A hood front normally stays well below that, but keep the box away from the area straight above the hob.
