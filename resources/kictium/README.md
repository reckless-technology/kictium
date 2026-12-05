# Kictium icon source

The Kictium application icon (chosen 2026-11-28, issue #182).

- `kictium.svg`: the master artwork. Its shadows use `feDropShadow`, which Inkscape and most icon tools cannot
  render (they draw a blank square).
- `kictium-svg11.svg`: the same artwork, with each shadow written as an SVG 1.1 filter chain (blur, offset, flood,
  composite, merge). Render the icon sizes from this file.
- `kictium-reference.jpg`: a 2000 px browser render of the master, showing the intended look.

- `kictium-small.svg`: the simplified form used below 32 px (hexagon, badge, a bolder Kt and the dot; no traces,
  bevels or shadows).
- `png/`, `windows/`, `macos/`: the renders the build uses, made by `tools/reckless/kictium_icons.py` and committed so a
  build needs no Inkscape. Regenerate with `python3 tools/reckless/kictium_icons.py` (Inkscape 1.x and Pillow).

Every program with an icon slot has its own Kictium icon: the same hexagon, badge and dot
with the Kt replaced by a two-letter mark (Sc schematic editor, Sy symbol editor, Pc PCB editor, Fp footprint editor,
Gb Gerber viewer, Ca calculator, Ds drawing sheet editor, Fa footprint assignment, 3d 3D viewer, Pm plugin and content
manager). `tools/reckless/kictium_icons.py --editors` makes them from the master with the mark as a parameter, into
`variants/` (the SVGs), `png/`, `windows/` and `macos/`, each named `kictium-<id>` where `<id>` is the program's short name
(`sch`, `pcb`, `gbr`, `calc`, `dws`, `fp`) or, for a tool inside a program, the KiCad bitmap name without `icon_`.

- Linux: the hicolor PNGs (16 to 512 px) and scalable SVGs install under the names the launchers ask for (`kicad`,
  `sch`, `pcb`, `gbr`, `calc`).
- Windows: each program's `.rc` names its Kictium `.ico`. macOS: the top-level `CMakeLists.txt` picks each bundle's
  `.icns` and the Info.plists name it.
- In the programs (frame icons, About-box logo, launcher buttons, splash): the image archive is made from a staged copy
  of `png/` with the Kictium renders laid over every program's `icon_*` bitmaps and over `splash*`
  (`cmake/BuildSteps/KictiumBitmaps.cmake`), so the KiCad files stay in the tree.

With the option off, every KiCad icon is used as before.

File-type icons (#204) are in `files/`, drawn by `tools/reckless/kictium_file_icons.py` from the program art above: `svg/`
and `png/` (16, 32, 48 and 128 px) for the Linux MIME icons in the hicolor theme, named for the MIME types'
generic-icon names; `windows/` (`.ico`, embedded by the `.rc` files under the `IDI_FILE_*` ids) and `macos/` (`.icns`,
named by `CFBundleTypeIconFile` in the Info.plists).
