# Sealed case

A weatherproof, wall-mounted, FDM-printed case for the ESP32 access control board. It comes in two versions:

- **Reader case:** an HID ProxPoint Plus 6005 is screwed to the lid, and its pigtail goes into the case through a grommet.
- **Board case:** the board only, for a reader mounted somewhere else.

![Sealed reader case, v7](v7/images/sealed-reader-case-v7.png)

Current version: **v7**. Earlier versions are in [CHANGELOG.md](CHANGELOG.md).

| | |
|---|---|
| Outside | 111 x 88 x 44 mm, plus a 14 mm mounting tab on each side |
| Case | PETG: base and lid |
| Seals | TPU 90A: grommets, USB-C plug, reader pad. RTV silicone cured in the lid groove |
| Lid | 4 x M3 low-head bolts into heat-set inserts |
| Cable entries | 2 on the bottom wall (reader and power), 2 on the left wall (jumper bundles), each with a TPU grommet |
| USB-C | Opening in the right wall, closed by a tethered TPU plug |
| LEDs | PWR and IO8 show through two light pipes in the lid |

Use plain PETG or glass-fiber PETG for the case. Avoid carbon-fiber PETG: the ESP32 antenna is about 2 mm from the left wall, and carbon fiber absorbs 2.4 GHz.

## Files

All in [`v7/`](v7/):

| Folder | What's in it |
|---|---|
| `3mf/` | OrcaSlicer projects for the Anycubic Kobra S1 (0.4 mm nozzle), one plate per material and case |
| `stl/petg/` | `base.stl`, `lid-reader.stl`, `lid-board.stl`, in print orientation |
| `stl/tpu/` | `usb-plug.stl`, `cable-grommet.stl`, `jumper-grommet.stl`, `reader-pad.stl`, `pigtail-grommet.stl`, in print orientation |
| `source/` | SolidCraft designs and the Python scripts that generate them |
| `images/` | Renders |

## Parts to print

| Part | Material | Reader case | Board case |
|---|---|---|---|
| `base.stl` | PETG | 1 | 1 |
| `lid-reader.stl` | PETG | 1 | |
| `lid-board.stl` | PETG | | 1 |
| `cable-grommet.stl` | TPU 90A | 2 | 2 |
| `jumper-grommet.stl` | TPU 90A | 2 | 2 |
| `usb-plug.stl` | TPU 90A | 1 | 1 |
| `reader-pad.stl` | TPU 90A | 1 | |
| `pigtail-grommet.stl` | TPU 90A | 1 | |

The 3MF plates already hold the right parts and quantities:

| Plate | Time | Filament |
|---|---|---|
| `reader-case_PETG.3mf` | 4 h 50 m | 144 g |
| `reader-case_TPU-90A.3mf` | 35 m | 12 g |
| `board-case_PETG.3mf` | 4 h 48 m | 144 g |
| `board-case_TPU-90A.3mf` | 26 m | 8 g |

The times and weights are OrcaSlicer 2.5.3 estimates with Anycubic's stock profiles. Your filament profiles will change them; TPU in particular prints slower than this.

## Printing

### Case (PETG)

1. Open `reader-case_PETG.3mf` or `board-case_PETG.3mf` in OrcaSlicer.
2. The parts use filament slot 3, which is set to Anycubic PETG. Select your own PETG profile if you use a different one.
3. Print with no supports.
   - The base prints open side up. The entry ports have a 45 degree underside so they print without support.
   - The lid prints top face down, so the outside face is smooth and flat.
4. The plate already sets 4 walls, 4 bottom and 5 top layers, and 25% gyroid infill. Keep at least 4 walls: the seal and the inserts depend on solid walls.

On another printer, import the STLs from `stl/petg/` as they are. They are already in print orientation.

### Seals (TPU 90A)

1. Open `reader-case_TPU-90A.3mf` or `board-case_TPU-90A.3mf`.
2. The parts use filament slot 1. **Set slot 1 to your TPU 90A profile before slicing.** The template has PLA in that slot.
3. On the Kobra S1, feed TPU from the external spool holder, not the ACE Pro.
4. The plate sets 3 walls and 100% infill, so the grommets compress evenly. Print with no supports.
   - The grommets stand on their inner flange.
   - The USB plug lies on its cap. Its tether prints flat and bends into place when fitted.

## Hardware

| Qty | Part | Where |
|---|---|---|
| 4 | M3 heat-set insert for a 4.0 mm hole, up to 6 mm long | Base corner bosses (lid bolts) |
| 4 | M3 x 8 DIN 7984 low-head socket cap screw | Lid, sits flush in the counterbores |
| 4 | M2 heat-set insert for a 3.2 mm hole, up to 4.5 mm long | Board standoffs |
| 4 | M2 x 5 screw | Board |
| 2 | M3 short heat-set insert for a 4.0 mm hole, 3 mm long | Reader mounting, from the top of the lid (reader case only) |
| 2 | M3 pan-head screw, long enough for the reader base, 1 mm pad and 3 mm insert | Reader (reader case only) |
| 2 | 4 mm (#8) wall screw | Mounting tabs, 4.5 mm holes |
| 1 | Neutral-cure RTV silicone (oxime or alkoxy, "sensor safe") | Lid seal |
| 66 mm | 1.75 mm clear PETG filament | Light pipes, cut into two 32.6 mm pieces |
| | 2-part epoxy | Light pipes |

Do not use acetoxy RTV, the kind that smells of vinegar. It gives off acetic acid, which corrodes the board inside a closed case.

The grommets take cables of about 5.2 mm OD (reader and power) and an 8 mm bundle of jumper wires. Recommended reader cable: Alpha 1295C, 22 AWG, 5 conductors, shielded.

## Assembly

1. **Inserts.** Press the four M3 inserts into the base corner bosses and the four M2 inserts into the board standoffs. For the reader case, press the two short M3 inserts into the blind holes in the lid top. Keep the 1.5 mm floor under them intact: it seals the lid.
2. **Light pipes.** Push the two PETG filament pieces into the lid bores from the top until about 0.3 mm stands proud of the lid. Fill the countersink around each one with epoxy.
3. **Seal.** Run a bead of RTV into the groove around the base rim, a little proud. Scrape it flush with the rim using a card. **Leave the base open overnight to cure.** The groove is wider at the bottom, which holds the cured silicone in place when the lid comes off.
4. **Grommets.** Push each grommet in from inside the case: the flange stays inside and the lip seats on the port face. Thread the cables through before fitting the board.
5. **Board.** Screw the board onto the standoffs with the four M2 screws. Wire the WAGO blocks and plug in the jumpers.
6. **USB plug.** Push the barbed pin on the end of the tether into the small hole in the right wall, then press the plug into the USB-C opening.
7. **Reader (reader case only).** Feed the pigtail down through the pigtail grommet in the lid. Lay the TPU pad on the lid, then screw the reader down through the pad into the short inserts.
8. **Lid.** Close the lid on the cured seal and tighten the four M3 bolts evenly until the lid sits on the rim. The 0.8 mm tongue presses 0.6 mm into the silicone.
9. **Mounting.** Mount the case with the cable entries facing down and screw through the two side tabs.

The lid can be opened and closed again without redoing the seal. If the silicone is damaged, peel it out and fill the groove again.

## Rebuilding from source

The design is generated by Python and built with SolidCraft's command-line tool. You need `solidcraft-cli`, Python 3 and the `trimesh` and `numpy` packages.

```bash
cd case/sealed/v7/source
python3 build.py out                                         # both cases: out/*.sc and out/stl-raw/
python3 plates.py out/stl-raw kobra-s1-template.3mf out/plates  # print-oriented STLs and 3MF plates
```

- `sealed_case.py` holds every dimension. `python3 sealed_case.py [--reader] [--mock] steps.json` writes the build steps on their own. `--mock` adds a ProxPoint mock-up for fit checks.
- `plates.py` takes a blank project saved from OrcaSlicer as its template, so the plates keep that printer's settings. To target another printer, save an empty project for it and pass that file in place of `kobra-s1-template.3mf`. Large parts need a bed of at least 230 x 230 mm.
- The fit-check model (case plus the board's KiCad STEP and jumpers) is not included: at about 10 MB it exceeds the repository's file-size limit.
