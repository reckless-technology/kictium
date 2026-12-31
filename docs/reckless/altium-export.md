# Exporting to Altium Designer

Kictium writes a design as Altium Designer files (issue #273). The files have been opened and checked in Altium Designer
21.7.2:

- **2026-12-01**, 15 boards and their schematics, of designs saved by Altium Designer 09 through Release 20: they open,
  Altium's design rule check gives what it gives for the originals, and the netlists are identical (#306, #333).
- **2026-12-20 to 2026-12-23**, exports of the demo projects, and small libraries and boards made for the purpose: the
  faults found then are fixed, most of them opened in Altium again (#940 to #943, #967 to #970, #983, #989).

The whole set has not been opened again since the writers changed after 2026-12-01. The automated tests check that
Kictium's own Altium importer reads the files back to the same netlist and the same pad-to-net connectivity, and compare
records with files made in Altium.

## What is written

`File > Export > Altium Designer Project...` (the project manager, the schematic editor and the PCB editor all run the
same export) asks for a directory and writes, named after the project:

| File | Holds |
|---|---|
| `<name>.PrjPcb` | the project: lists every document below |
| `<name>.SchDoc` and one `.SchDoc` per further sheet | the schematic sheets, with their hierarchy |
| `<name>.SchLib` | the symbols the sheets use, once each |
| `<name>.PcbDoc` | the board: stackup, outline, nets, footprints with their pads, tracks, vias, pours, classes, rules, 3D models, dimensions |
| `<name>.PcbLib` | the footprints the board uses, once each |
| `<name>-altium-export.txt` | the log: the files and each loss, as the summary dialog shows them |

Unsaved changes are saved first (with a question). A summary dialog follows, with the losses listed and the files in a
"Details" pane.

`File > Export > Library as Altium...` in the symbol editor and the footprint editor writes the selected library as a
single `.SchLib` or `.PcbLib`, with the same summary.

## Command line

```sh
kictium-cli project export altium -o <dir> project.kicad_pro   # schematic, board and libraries
kictium-cli sch export altium -o <dir> project.kicad_sch       # .PrjPcb, .SchDoc, .SchLib
kictium-cli pcb export altium -o <dir> project.kicad_pcb       # .PcbDoc, .PcbLib, added to the .PrjPcb
```

The schematic and the board halves share one `.PrjPcb` in the directory, whichever runs first, and running one again
lists nothing twice. Without `-o` the directory is `<name>-altium` beside the input. Losses are warnings on stderr, one
line per reason with the number of items (`Warning: 3 not kept: PcbDoc: zone minimum width, ...`); the exit status is
non-zero only for an error.

## Known losses

The writers count what they leave out or change, and the export reports each reason with its number of items. The
reasons are the writers' own: see the pull requests of the writers (#275, #276, #278, #279, #281) for what each keeps.
In short:

- Schematic: images, tables, groups, rule areas, directive labels, title block comments and bus-to-bus entries are not
  written. Fonts name no face. A symbol library's losses are not counted (the `.SchLib` writer has no counter yet).
- Board: zone minimum width, island removal, corner style and per-zone clearance (one polygon rule), microvias (written
  as blind vias), teardrops, orthogonal and leader dimensions, text boxes, tables, groups, custom pad shapes that Altium
  has no pad shape for (written as a region), outline fonts and hidden text.
- Keep-outs: a rule area that keeps tracks, vias, pads and pours out of every copper layer of the board is written on
  Altium's Keep-Out layer, which its clearance rule never checks. Any other rule area is written as a region on each
  copper layer it covers, which Altium holds to its clearance rule (KiCad holds a rule area to none), so a track
  running beside one can show a Clearance violation in Altium that KiCad does not report.
- Libraries: rectangular holes that are not square, and the layers Altium has no counterpart for.

## Tests

`qa/tests/cli/test_altium_export.py` exports `demos/pic_programmer`, imports the `.PrjPcb` back through Kictium and
compares the netlist and the board's pad connectivity. The writers' own round-trip suites are in `qa/tests/eeschema`
and `qa/tests/pcbnew`. `qa/tests/ui/case_altium_export.py` opens the export dialog from the PCB editor menu and shows the
summary dialog.
