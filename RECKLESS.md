# KiCad, Reckless build

This is a modified version of [KiCad](https://www.kicad.org), maintained by Reckless Technology
(github.com/reckless-technology/kictium). It is not an official KiCad release and is not endorsed by the KiCad project.

- **Based on:** KiCad's development line (upstream `master`, gitlab.com/kicad/code/kicad), which becomes KiCad 11.
  Files it saves use the KiCad 11 development format, which KiCad 10 cannot open. One exception: a board or footprint
  that carries a 3D body with an outline of its own (below, #206) does not open in KiCad at all.
- **Modified:** from 2026-11-22. Branch `reckless/main` is upstream `master` plus our changes, rebased onto upstream
  only when we choose to; every change is a separate commit, listed by `git log upstream/master..reckless/main`.
- **License:** GNU GPL version 3 only (`GPL-3.0-only`; see `LICENSE` and `LICENSE.README`). Kictium as a whole is
  distributed under version 3 of the License only, never "or later". Files that come from KiCad, or are split or
  adapted from a KiCad file, keep their authors' notices unchanged (the GPL requires existing notices to be kept, and
  "or later" permits distribution under version 3); files written wholly for Kictium carry a GPLv3-only notice.
- **Builds** identify themselves with a `-reckless` suffix in Help > About.
- **Kictium:** the name this build is released under. Every build is Kictium: the programs call themselves Kictium and
  print the Kictium version beside the KiCad base version (there is no branding option, since 2026-11-29). See `NOTICE`
  and `docs/reckless/kictium-release.md`.

## What we change and why

Fixes first: the Altium importer faults we met converting our own designs, each also reported upstream
(gitlab.com/kicad/code/kicad issues #26126-#26133). Each fix starts on its own `fix/*` branch from `reckless/main`
and lands as one commit. We don't offer the changes back to KiCad unless KiCad asks for them.

Faults shared with upstream: faults found in our own work whose cause is in KiCad's code too, each with how that was
established.
- #676: the router's shove loses a via that it pushed twice, and refuses the move. Established by reading upstream
  `master` at ba2809a3c4 (2026-12-21), not by running it.

House fonts (#47): our installed build uses Noto Serif for menus, dialogs and panels, and Monaspace Xenon for
fixed-width text (the custom rules editor, text-variable fields, the scripting console). Two mechanisms, both behind
the `KICAD_HOUSE_FONTS` option, on when `KICAD_VERSION_EXTRA` is `reckless` and off otherwise, so a build without it is
stock KiCad:
- Fixed-width: on Linux the desktop entries start each program through `env` with `FONTCONFIG_FILE` pointing at
  `share/kicad/fonts/fonts.conf`, which includes the system configuration and maps `monospace` to Monaspace Xenon, so
  only KiCad's processes see it. Starting a program by hand from a shell skips the entries.
- Proportional: with wxGTK, `PGM_BASE::InitPgm()` calls `KIPLATFORM::UI::SetInterfaceFontFamily( "Noto Serif" )`
  before any window exists, whatever started the program. It swaps only the family in the desktop's `gtk-font-name`,
  keeping its size, at application priority, which holds over the desktop's XSETTINGS font. If Noto Serif is not
  installed the desktop font is left alone.

Bundled (#127): the house build carries Noto Serif and Monaspace Xenon (Regular and Bold, with their OFL texts, from
`resources/fonts/house/`, whose README names the source commit) and installs them in KiCad's data directory
(`share/kicad/fonts/house`; `Contents/SharedSupport/fonts/house` in the macOS bundle), on all three platforms. The
first use of `Fontconfig()` adds that directory to the process's own fontconfig (`FcConfigAppFontAddDir`, in
`FONTCONFIG::AddApplicationFontDirectory`), so `FindFont( "Noto Serif" )` and `FindFont( "Monaspace Xenon" )` succeed
with nothing installed on the system, whatever started the program, and the schematic default (#48) and the overlay font
(#50) find the faces. The Linux `FONTCONFIG_FILE` launcher entry is now needed only for the `monospace` alias. The
interface font on Windows and macOS is the platform sessions' part: `KIPLATFORM::UI::RegisterPrivateFonts()` and
`SetInterfaceFontFamily()` are called on every platform and are empty on wxMSW and wxOSX until they add it.

Schematic text defaults to Noto Serif (#48): `appearance.default_font` ships as Noto Serif when fontconfig lists that
family, and as the KiCad stroke font otherwise. New text carries no font of its own, so it follows the setting when
drawn. The choice is made when the settings object is built, because fontconfig answers a missing family with some other
font, never the stroke font. No migration touches the key: a file that names a font keeps it. Text saved with no face of
its own, which includes every pin's name and number and most fields, follows the setting too, so existing schematics
draw and plot in Noto Serif; the preference set back to "KiCad Font" restores the stroke font.

PCB text has a default font face too (#49), set per layer class in Board Setup > Text & Graphics Defaults beside size,
thickness and italic, stored in `BOARD_DESIGN_SETTINGS` (`defaults.silk_text_font`, `copper`, `fab` and `other`, in the
`.kicad_pro`). It has three states: **not set**, the empty string, which is the default and what an absent key reads as
(shown as "(not set)" in the grid); an explicit "KiCad Font", the stroke font; or a face. Not set leaves everything as
it was: `StyleFromSettings()` keeps the face an existing item has, so restyling a footprint's fields, the netlist update
and the global edit dialog never strip a face, and the drawing tools give new items no font. An explicit "KiCad Font" or
a face is applied by `StyleFromSettings()` and by the text, text box and dimension tools. A board with "Embed fonts" on
embeds the fonts its items use, and `BOARD::GetFonts()` now includes footprint fields and text as well as board
drawings.

The footprint editor's own defaults have the same setting (#85), with the same three states and the same grid column, in
Preferences > Footprint Editor > Defaults, stored in the footprint editor settings (`design_settings.silk_text_font`,
`copper`, `fab` and `others`). A new footprint's reference, value and default text items take it, as do fields added
in the footprint properties and text drawn in the footprint editor. Not set leaves them in the stroke font, as before.

Editor overlay text is in the house font too (#50): pad numbers and net names on pads, tracks and vias, drawn by the
OpenGL and Vulkan canvases from a built-in bitmap font (a multichannel signed distance field atlas). The house build
compiles that atlas from Monaspace Xenon Regular (`common/gal/opengl/bitmap_font_xenon_*.c`, OFL text beside them)
instead of upstream's Ubuntu Mono, which a build without `KICAD_HOUSE_FONTS` keeps byte for byte. It has upstream's
1235 codepoints and encoding; the 548 Xenon lacks (Greek Extended, most of Latin Extended-B, some Cyrillic, private-use
symbols) keep Ubuntu Mono's glyphs, centered in Xenon's advance. `tools/gal_bitmap_font/make_house_atlas.py` rebuilds
it, and its README names the tool, the font and the command. The measure tool's labels, which need a drop shadow the
bitmap font cannot draw, use Xenon Bold as outlines in the house build when Xenon is installed.

`appearance.overlay_font` in `kicad_common.json` ("Overlay font" in Preferences > Common) can put the overlay text in
any other installed face instead, drawn as outline glyphs, which costs more: on the demos/video board a full repaint
of every item took about six times as long. It ships as "KiCad Font", the built-in font. The schematic's bitmap
stand-in for selected text too small to read always keeps the built-in font.

The canvases have a Reckless color theme (#65, piece 1), a built-in theme named "Reckless" beside KiCad Default and
KiCad Classic, for the schematic, symbol, PCB and footprint editors, gerbview and the 3D viewer. It is dark, on the
near-black plate of the Reckless apps, with cream ink for text and amber for selection and highlight in the schematic
editors. Every layer color was chosen by its WCAG contrast against the canvas, so that layers differ by lightness first
and hue second: `tools/reckless/reckless_color_theme.py` holds the look's colors, each cited to its source, and a
contrast ratio per item; it writes `common/settings/reckless_color_theme.json` and prints the contrast table, and
`--check` (the `reckless_color_theme_is_current` test) fails when the two drift apart. The file is built into kicommon
and holds no parameters once loaded, so a settings reload or reset never changes it. The `KICAD_HOUSE_THEME` option, on
when `KICAD_VERSION_EXTRA` is `reckless`, makes it the theme a new configuration starts in, and the 3D viewer's "user"
theme is made from it; a color print starts in KiCad Default, since paper is white. An existing configuration keeps
the theme it names. To go back to upstream's look, pick KiCad Default in Preferences > Colors in each editor. In the
PCB and footprint editors, selection and net highlight are not theme colors: KiCad brightens the item's own color and
dims the rest, so they are not amber there.

The icons have a third set, "Reckless" (#65, piece 3), beside Light and Dark in Preferences > Common > Icon theme
(`appearance.icon_theme`, `ICON_THEME::RECKLESS`, `BITMAP_INFO::THEME::RECKLESS`). It is KiCad's own dark set recolored
by `tools/reckless/reckless_icon_recolor.py`, never by hand: the script writes `resources/bitmaps_png/sources/reckless/`
(709 SVGs, 6.2 MB, one for each dark one) and CMake's `THEMES` list makes the PNGs from them the way it does for Light
and Dark (`MAINTAIN_PNGS`, Inkscape, zopflipng), named `*_reckless_<size>.png` (2725 files, 2.6 MiB, one for each dark
PNG the icon table names). The rule changes color values only: a gray becomes cream's hue at a monotonic luminance map
(the dark set's glyph color `#ded3dd` becomes the look's cream `#e8dcc8`), the blue accent becomes amber at the same
luminance, a yellow highlight becomes amber, and green and gold keep their hue and luminance. The pink red that means
delete or error is moved darker, `#f2647e` becoming `#cb3f5e`, so that it is at least 2.1:1 below amber by luminance and
3.1:1 above the panel (3.64:1 on `#1b1a1d`), because luminance, not hue, is how these icons are told apart. Where a rule
would merge two colors that stood apart in one icon, the script tries the variants named in `VARIANTS` for that icon,
and `generate --check` (the `reckless_icon_set_is_current` test) fails when a file is not what the script makes. KiCad's
own application icons (`icon_*.svg`) are copied unchanged: they are its branding and carry no Reckless mark. The set is
the default for a new configuration under `KICAD_HOUSE_THEME`; Light, Dark and Automatic keep their meaning and an
existing configuration keeps the choice it names. An upstream build keeps the Reckless PNGs out of `images.tar.gz`,
hides the Reckless choice, and is otherwise unchanged; the committed Light and Dark SVGs and PNGs are untouched.

Kictium is Altium-style only (#133, #208): there is no switch between ways of working, and the KiCad-style branches are
gone. The settings that once followed a choice (a -1) default to their Altium-style value, and the Altium mouse preset
is the default of a new configuration (an existing one that has not had it gets it once at startup, with an info bar).
The design is `docs/reckless/altium-style.md`, a reference to what the code does now; the note as it stood before
2026-12-20, with its numbered steps and tables, is frozen in `docs/reckless/altium-style-history.md` (#925). Hotkeys
resolve in layers ([`#hotkey-layers`](docs/reckless/altium-style.md#hotkey-layers)): compiled default, then the legacy
file, then the table, then the user's file. The table is `common/interaction/default.hotkeys`, in the `user.hotkeys`
format and embedded at build time like the color theme, and a key it binds is taken from every action it does not
name, so a single-letter default never fights a table key. There is one user file, `user.kictium.hotkeys`, and "Reset
to defaults" in the hotkey editor means the table's defaults. The code is `include/hotkey_defaults.h` and
`common/hotkey_defaults.cpp` (the layer), `include/view_presets.h` (the 2D view presets and the dimming step),
`include/slow_click.h` and `include/camera_drag_mode.h`. The table holds the roots of the key sequences and the direct
keys for the actions that exist (#136; what is left out is listed at the top of the file). A key is taken in the scope
of the action that binds it: a `common.` action takes it in every editor, a `sch.` or `pcb.` one in its editor only, so
the two editors can give a key different meanings. Menus are data (#135,
[`#menus-as-data`](docs/reckless/altium-style.md#menus-as-data)): `MENU_DEF` (`include/menu_def.h`,
`common/interaction/menu_def.cpp`) is a declarative tree of labels with `&` mnemonics, actions, submenus, separators and
named slots, with no wx widgets in it, so the key-sequence engine reads the same tree. `BuildMenuBar()` and
`BuildActionMenu()` turn a tree into menus, and `BuildConditionalMenu()` into the right-click menus, whose entries
follow the selection. The trees are `SchMenuBar()` (`sch/interaction/sch_menus.cpp`), `PcbMenuBar()`
(`pcb/interaction/pcb_menus.cpp`), `FootprintMenuBar()` (`pcb/interaction/footprint_menus.cpp`), `SymbolMenuBar()`
(`sch/interaction/symbol_menus.cpp`) and `GerbviewMenuBar()` (`gbr/gerbview_menus.cpp`), each with a short list of
deliberate omissions that the tests use, and the right-click trees `SchContextMenu()` and `PcbContextMenu()`. Each
editor's `doReCreateMenuBar()` builds its bar from its tree.

Key sequences (#136, [`#key-sequences`](docs/reckless/altium-style.md#key-sequences); `include/key_sequence.h`,
`common/interaction/key_sequence.cpp`, `common/tool/key_sequence_controller.cpp`). A sequence is a path of mnemonics
through the same trees, so the menu bar and the keys cannot drift: `P` `V` `N` is Place, Directives, No Connect Flag.
`KEY_SEQUENCE` is the state machine (no wx widgets, no timer; it is tested without a GUI) and `KEY_SEQUENCE_CONTROLLER`,
which the tool manager makes when the first root runs, owns the hint timer, the status bar and the popup. The roots are
real `AS_GLOBAL` actions that the default table binds to their letters: `common.Sequence.place`, `.edit`, `.move`,
`.select`, `.deselect`, `.align`, `.jump`, `.view`, `.project`, `.design`, `.tools`, `.reports`, `.options` and `.file`
in both editors, `sch.Sequence.zoom` (`Z`) and `pcb.Sequence.route` (`U`) and `.nets` (`N`). A root runs
`TOOL_MANAGER::BeginKeySequence()`; a pending sequence reads the next key at the top of `TOOL_MANAGER::DispatchHotKey()`
before any hotkey does (`Esc` arrives there as a cancel event, and a mouse button abandons the sequence), so a root with
no key never creates the controller. An action of the active tool keeps its letter inside a command through the ordinary
rule that a context action beats a global one. `MENU_DEF` has two additions for the engine: an entry can be `KeyOnly()`
(the menu builders skip it: the second way to type an action, or a popup such as `Z`) and a leaf can `ByKey()` run
another action than its menu entry (View > Zoom In zooms about the window center, `V` `I` about the cursor). After
`input.key_sequence_hint_delay_ms` (300, 0 for at once; set in Preferences > Common > Editing, "Key sequence popup
delay", 0 to 2000 ms in steps of 50, and read at each key, so a change applies in every open editor without a restart;
the file accepts up to 5000) without the next key the popup of the pending menu is shown at the cursor, built by the
menu bar's own builder, and its native mnemonics take over (the engine has consumed the keys typed so far, so none is
lost while it maps); a sequence completed before the delay shows nothing. The keys typed so far show in the status bar's
tool field (`P ›`). On macOS the popup carries the letters as accelerator text (`MENU_DEF::WithLetterHints()`, compiled
for `__WXMAC__` only and not run there).

Polygon pours (#298; `pcb/zone_pour_state.{h,cpp}`, `pcb/tools/zone_filler_tool.cpp`, `pcb/tools/drawing_tool.cpp`).
KiCad's zone filler stays underneath; a polygon pour is a copper zone that is not a rule area, a teardrop area or a
footprint's. `P` `G` (Place > Polygon Pour, `DRAWING_TOOL::DrawZone`) starts at once with no dialog, taking the settings
of the last pour placed in the session (the board's defaults before the first), a unique name ("Polygon Pour", "Polygon
Pour_1") and the highlighted or selected net. The heads-up display names the corner mode ("Placing Polygon Pour: Line
90/45", `Line 90` or `Line Any Angle`, from the angle snap), a right-click closes the shape and placement stays active,
a right-click with no shape under way ends it, and one Ctrl+Z removes the whole pour (one commit). `T` `G` is Tools >
Polygon Pours with live counts in its captions (`MENU_DEF::WithCaption`, re-evaluated each time the menu is built or
opened, `ACTION_MENU::SetDynamicItem`): Repour All (`A`), Repour Selected (`R`), Repour Modified (`O`), Polygon Manager
(`M`), Shelve (`H`) and Restore (`E`), each grayed when it has nothing to act on. **Modified** is the zone's own
needs-refill flag (set by any change of outline or settings, cleared by a fill) or a pour that has no fill at all;
**Shelve** unfills every pour and hides it, outline included (the painter and the selection tool skip a shelved zone,
and the filler never fills one), **Restore** shows them again unfilled, so they are modified until repoured; both are
one undo step. The shelved state is saved in the board file, as the custom property `kictium_shelved` of each shelved
pour (the `(custom_property ...)` entry every KiCad version reads, keeps and writes back, so a board saved here opens in
stock KiCad and keeps the state through its own save; the board-level `(property ...)` list was rejected because every
load and save replaces it with the project's text variables). A shelved pour is saved unfilled, and one that another
program refilled is unfilled on load. A board saved before this has its shelved pours in the project's local settings
(`board.shelved_pours` in the `.kicad_prl`): they are taken into the board once, when it has none of its own, and the
list is dropped from the `.kicad_prl` when the board is saved. A modified pour is drawn as a light diagonal pattern over
a faint tint in its layer color, so it differs from a poured one by pattern and luminance, never by hue alone. The
Polygon Manager (`DIALOG_ZONE_MANAGER`) lists Area beside Name, Net and Layers, then check boxes for Shelved, Modified
(read only), Locked and Ignore On-Line DRC Violations. Under the list, four buttons open menus, as Altium's do:
Repour... (Modified, Selected and Violating Polygons with their counts, then Force Repour All Polygons), Shelving...
(Shelve... and Unshelve...), Locking... (Lock... and Unlock...) and Violations... (Ignore Violations... and Keep
Violations...), each of those a submenu of All Polygons and Selected Polygons. A check box makes the same change as the
menus (`POLYGON_POURS::Change`). Every change is made on the dialog's copies and lands with OK, like the rest of the
dialog. A repour fills the copies at once, around the other copies as they stand, and OK keeps those fills. Violating
pours are those a DRC marker names, waived markers aside. Ignore On-Line DRC Violations is the custom property
`kictium_ignore_online_drc`, kept as the shelved state is: the on-line DRC drops a violation that names such a pour, and
a batch DRC still reports it. A second row of buttons has Altium's New Polygon From..., New Clearance Rule..., New
Connect Style... and Polygon Class..., each opening a menu (mnemonics `W`, `L`, `N` and `S`). New Polygon From... adds a
pour copied from the selected one (Selected Polygon: its outline, layers, net, settings and class, unpoured, neither
shelved nor locked) or following the board's outer outline, cut-outs left to the filler (Board Outline: with the
selected pour's layers and settings, or on the current copper layer with the board's default settings and no net;
`POLYGON_POURS::NewPourFromPour`, `NewPourFromBoardOutline`). The new pour is named uniquely and takes the lowest
priority; it is put on the board at once, so the dialog lists, edits and repours it like any other, and the manager's
commit adds it with OK, while Cancel takes it off the board again. A pour's class (Altium's Polygon Class) is the custom
property `kictium_pour_class` on each pour, shown in a Class column; stock KiCad keeps it but shows no class column. New
Clearance Rule... and New Connect Style... offer the selected pour or its class, then the clearance or Altium's Relief,
Direct or No Connect, and add the rule as the Rule Wizard adds one (`POLYGON_POURS::AddPourClearanceRule`,
`AddPourConnectStyleRule`): an ordinary rule of the project's `.kicad_dru`, Clearance or Polygon Connect Style in Design
Rules, of the highest priority of its kind, named for where it came from (`Pour_<name>_Clearance`,
`PourClass_<class>_ConnectStyle`). Its condition is `A.Type == 'Zone' && A.Name == '<name>'` or `A.Type == 'Zone' &&
A.customProperty('kictium_pour_class') == '<class>'`, which the engine tries both ways round. A rule for an unnamed pour
first gives the pour a unique name. The rules are saved with OK, as Design Rules saves them; Cancel leaves the
`.kicad_dru` as it was, and the pour's new name undoes with the manager's commit, but the saved rule does not, being a
project file. Auto Generate (mnemonic `G`), beside KiCad's own auto-assign, which keeps its name and its way, orders the
pours as Altium's does: on each layer by outline area, smallest first, the first poured taking the highest priority
(`POLYGON_POURS::AutoGeneratedPriorities`). The poured copper area, the net and the net's pad count play no part, and a
pour's area is its outlines' with holes not taken out. A priority only matters between pours that share a layer, so one
order over all the pours is each layer's own, and the pours take priorities from one less than their number down to 0.
Two differences from Altium, on purpose: pours of equal area keep their current relative priority, where Altium's order
for them looks like an unstable sort; and no pour is renamed, where Altium rewrites a name of the form
`<net>_L<layer>_P<index>` to a counter that only grows, which would overwrite names people chose and that rules match
pours by. Animate Pour Order (mnemonic `M`, #704), beside Auto Generate, chooses each row of the list in turn, from the
first to the last, every half second, as a click on each would, so the preview shows each pour alone; it ends on the
last row and changes nothing (`POLYGON_POURS::POUR_ORDER_ANIMATION`). While it runs the editor's selection, layer and
view stay as they were, as Altium's do. Unlike Altium's, the dialog answers while it runs: a second press (the button
reads Stop Animation), Esc, a row chosen by hand, or a change to the list stops it where it is, and Esc only closes
the dialog when no animation runs. `KICTIUM_POUR_ORDER_STEP=key` holds each row until F8, for the UI case. Beside
its preview, Outline Vertices (`PANEL_ZONE_OUTLINE_VERTICES`) lists the selected pour's corners with X,
Y and Arc Angle, in the user's units and from the user origin. X and Y are edited in place; Add puts a corner halfway
along the edge after the selected one, and Delete removes the selected corner where three or more stay
(`POLYGON_POURS::OutlineVertices` and the edits beside it). A pour drawn as one shape numbers its corners from 1, and
one with holes or several outlines labels each row with its outline and hole. A pour's outline has straight edges in
KiCad's file format, so Arc Angle is always 0 and read only. An edit marks the pour modified and lands with OK. A pour's
properties (`PANEL_ZONE_PROPERTIES`, in the manager and the zone dialog) carry Altium's fill options over KiCad's
controls, which stay the model. The Fill page (KiCad's Hatched Fill) has Altium's three fills as a choice: Solid,
Hatched, and None. None is an outline-only pour, never filled (the custom property `kictium_outline_only`). The filler
skips it, it is never modified, and a fill another program gave it is dropped on load; the rows Altium's None tab shares
with Hatched show grayed, as KiCad's hatch rows do, and its own Track width shows grayed with KiCad's hatch width,
Altium's one track width. The same page shows Arc approximation, read only, as KiCad's board setting. Altium's Optimal
void rotation is not offered (#704, the owner's decision of 2026-12-18): it turns the polygon around a round pad by half
a side, which at the default arc approximation moves less than a pixel, and with no export to Altium nothing would
carry the flag back; the Altium importer ignores it. Remove dead copper and Remove
islands less than are KiCad's island choice (`POLYGON_POURS::IslandRemovalFor`): dead copper removed is Always,
otherwise small islands removed is Below area limit, and neither is Never. KiCad's islands are copper connected to
nothing; the capture does not say whether Altium's area rule also takes small connected islands, so it does not here.
Remove necks less than is KiCad's minimum width: unticked, it is the smallest width the filler accepts. The filler makes
Altium's hatched-pour options, each a zone custom property absent for KiCad's own hatch (`ZONE::GetHatchFillLines`,
`IsSurroundingPadsWithOctagons`, `GetMinPrimitiveLength`). Horizontal and Vertical hatch (`kictium_hatch_lines`) cut
strips right across the fill instead of square holes, leaving lines one way along or across the hatch orientation; a
strip is kept out of the rings around pads rather than dropped, which would leave a solid band. Surround Pads With
Octagons (`kictium_pad_surround`) makes the ring that joins a round pad to the hatch an octagon, flats on the axes and
diagonals, and cuts the corners of a shaped pad's ring square. Min Prim Length (`kictium_min_prim_length`) leaves out a
piece of hatch whose longest extent is shorter than it; a stub still joined to the web is not a piece of its own, so it
stays. The Fill page has their controls, enabled for Hatched and grayed otherwise, as KiCad's hatch rows are. Hatch mode
has Altium's four: 90 Degree and 45 Degree hatch both ways and set KiCad's orientation to 0 or 45 at once, and
Horizontal and Vertical set their lines and leave the orientation. The two stay in step both ways
(`POLYGON_POURS::HatchModeFor`, `ApplyHatchMode`): an orientation of 0 or 90 shows 90 Degree, 45 or 135 shows 45 Degree,
and any other angle shows no mode and keeps its lines through OK. Surround pads with is Arcs or Octagons, and Min prim
length a length; `ZONE_SETTINGS` carries all three. The properties also have Altium's pour-over choice, under the island
options (`POUR_OVER`, the custom property `kictium_pour_over`, absent for KiCad's own fill, so stock KiCad fills such a
pour as it always has). Pour Over All Same Net Objects is KiCad's fill: the pour covers its net's tracks, arcs and
shapes and meets a higher-priority pour of its net at that pour's outline. Pour Over Same Net Polygons Only keeps the
clearance from its net's tracks, arcs and shapes, as from another net's (`ZONE_FILLER`'s track and shape knockouts).
Don't Pour Over Same Net Objects also keeps the clearance from a higher-priority pour of its net: from that pour's
outline, grown by the clearance (`ZONE_FILLER::appendSameNetPourClearance`), not from its fill, so the pour waits on no
other fill and comes out the same in whatever order the threads fill. Its net's vias connect, and its pads connect by
the pad connection, in every case. Keys taken: none (the roots `T` and `G` already existed; `O` and `E` are new
second-level mnemonics inside Tools > Polygon Pours).

A pour that moves (M, or a drag) shows its vertex handles on the moving shape (#718; `MOVING_POUR_HANDLES` in
`pcb/tools/edit_tool_move_fct.cpp`). The point editor's own handles end when the move tool activates and it must not run
during a move, so the move draws the same handles itself, from the pour's outline with the point editor's shared
builder, display only and rebuilt after each step; they leave the view with the move, and the point editor's handles are
back when the pour is put down. Only a single selected pour gets them. `ui_polygon_pour_move` checks them.

Edit > Select and DeSelect (#237) have Altium's items and letters, each on the selection tool
(`PCB_SELECTION_TOOL::selectByScope`). The commands that pick by rule (All on Layer, Free Objects, All Locked, Off Grid
Pads, Outside Area) get their items from `pcb/tools/pcb_select_scopes.cpp`, which touches no display and is unit-tested
on a constructed board; the tool then applies the selection filter and layer visibility, so a hidden layer or a filtered
kind is never selected. The area, line and lasso commands run a small modal loop in the same tool: two clicks or one
drag pick a rectangle or a line, a drag draws a lasso, a right click or Esc ends with nothing changed, and the objects
covered are taken by the same `CollectMultiple()` a drag uses. Connected Copper (`S` `P`, `Ctrl+H`) clears the
selection, then selects the copper connected to each object clicked until a right click or Esc. Edit > DeSelect is
reached by `X` and, as in Altium, by `E` `E` (a keys-only copy of the submenu). Select > Inside Area and Lasso Select
stay the stock mode-setters for the next drag. Left out because KiCad cannot do them (they are in `PcbMenuOmissions()`,
which the menu tests read): Select next (`Tab` in Altium) and Select overlapped (`Shift+Tab`), Physical Connection
Single Layer, and Component Connections, Component Nets and Room Connections. Live net highlighting (#222;
`pcb/tools/live_highlight.*`, `live_highlight_ramp.*`, `live_net_outline.*`) is Altium's Board Insight Live
Highlighting. With the pointer over a copper object and Shift held (the default; "only when Shift is down" is a setting)
the net is outlined in the outline color (pale yellow by default, with a black or white casing under it chosen by
`LiveHighlightCasingColor()`, so it reads by luminance on a light or a dark board) and everything else dims to the same
60 % the net highlight keeps. It eases in over 250 ms and out over 850 ms: `LIVE_HIGHLIGHT_RAMP` is the timing, with no
window and no clock of its own (tests in `test_live_highlight_ramp.cpp`), and a change of aim part way turns from where
the level is. It is off while a tool has a command running and while a mouse button is down (Altium's "Apply Highlight
During Interactive Editing" is off), and its settings (`aui.live_highlight_on`, `.live_highlight_shift_only`,
`.live_highlight_outline_color`) are in Preferences > PCB Editor > Display Options. The `LIVE_HIGHLIGHT` controller
listens to the canvas, runs a timer only while a ramp does, and changes nothing but the outline's alpha and the dim: a
retained scene composites its layers with the dim (`VIEW::InvalidateSceneLayerDims()`), and the default OpenGL canvas
recolors its cached groups in place, which costs in proportion to the board (one Ctrl+click highlight's worth per
frame), so a tick that arrives late, with the interface thread having used the processor in between, ends the ramp at
once. A tick that arrives late with the thread idle only waited for a processor on a busy machine (#754), and the ramp
carries on, since its level follows the clock. The trace mask `KICAD_LIVE_HIGHLIGHT` (with
`KICAD_ENABLE_WXTRACE=1`) logs frames, paint time and processor time of each ramp. **It ships switched off**
(`aui.live_highlight_on` false, unlike Altium): measured on real Windows hardware, holding Shift over GND on the
25k-item demo board stalled the window about 2.4 s on the press and again on the release, and Shift is held for every
Shift+click selection. It goes on by default once the dim is done in a shader, per item free. The UI suite turns it off
by default, as it does Board Insight's hover, because Shift-clicks would otherwise leave a ramp running under the next
picture.

Document tabs (#443; `docs/reckless/altium-style.md#document-tabs`). Each editor window has a strip of tabs over
upstream's `EDITOR_TABS_PANEL`; the schematic and the board stay in two windows. In the PCB editor a tab is a
`PCB_DOCUMENT` in a `PCB_DOCUMENT_HOST` (`pcb/widgets/`): the Board first, the Stackup (`D` `K`,
`PANEL_LAYER_STACK_MANAGER`, with Apply, the modified mark and a stale-board check) beside it, and `3`/`2` swap the
Board tab between 2D and a docked 3D view that keeps the camera and selects and cross-probes. The schematic editor has a
tab per open sheet, root first (`SCH_SHEET_TAB_SET`, a model with its own tests). Ctrl+Tab and Ctrl+F4 step and close
documents (View menu key equivalents on macOS), Ctrl+` opens the layer-preset switcher, and a PCB tab's right-click Save
raises it and saves the board; upstream's editors keep their own menu. Left out: split, tile and new window (#643), the
root sheet tab's inert close button (#644), and `T` `H` in the schematic (#645).

3D bodies (#206): a footprint's extruded 3D body (`PCB_3D_BODY`, upstream's) can carry an outline of its own, a polygon
in the footprint's frame, extruded instead of the shapes its layer names. Every body of a footprint is kept, read,
drawn in both 3D renderers and exported to STEP; upstream reads only the first and overwrites it with each later one.
The pins through the board are built with the first body. The Altium importer makes each extruded component body
(`MODEL.MODELTYPE=0`) one such body, with its polygon, overall and standoff heights and color; a body Altium projects
to the far side of the board from its footprint is left out with a warning. **A file with such a body does not open
in KiCad**: the outline is written as `(outline (pts ...))` inside `(model (type extruded) ...)`, and KiCad's reader
stops at a token it does not know there. It is written only when a body has an outline, so a board or footprint
without one stays readable by KiCad. The owner accepted this on 2026-12-12 over keeping the outlines on user layers,
which KiCad would open. The downgrade export to KiCad 10 and 9 drops 3D bodies altogether, as before. Not yet carried:
the IPC API's `Body3D` (no outline field), the IDF export and the footprint properties' 3D Models tab (both still the
first body).

DRC exclusions (#1008): a violation is excluded or made a violation again from the object's right-click Violations
submenu, which also lists the object's excluded violations, from the violation detail box's Exclude or Remove
Exclusion button, and from a selected marker's Exclude Marker or Remove Exclusion. Upstream does this only in the
older checker dialog, which `T` `D` no longer opens. **The word is "exclude"**, as in KiCad, not Altium's "waive": the
owner's choice on 2026-12-22, so that the commands match the rest of the interface and KiCad's documentation.

## Keeping up with upstream

`reckless/main` is rebased onto upstream `master` only when the owner asks, never on a schedule, so a rebase never
lands in the middle of fixes in progress (#24). When it is:

1. `git fetch upstream master`. If `reckless/main` already sits on it, there's nothing to do.
2. Tag the current head `pre-rebase/YYYY-MM-DD` and push the tag. A rebase rewrites every commit of ours, and the
   tag keeps the old SHAs reachable for anything that cites them.
3. Rebase on a branch `rebase/YYYY-MM-DD`. If a conflict can't be resolved mechanically, abort, open a `bug` issue
   naming the files and commits, and stop. Nothing is pushed.
4. Build with clang-20 and run the Altium import suites (`qa_sch` and `qa_pcb`, `Altium*`). Compare the
   warning count with the previous build.
5. The ruleset on `reckless/main` refuses a push whose head has not passed the `checks` and `linux` checks, and a
   rebased head is all new commits (#622). So push `rebase/YYYY-MM-DD` first and run CI on it by hand
   (`gh workflow run ci.yml --ref rebase/YYYY-MM-DD`; a push runs nothing, #613). Once both checks pass, push that
   same commit: `git push --force-with-lease=reckless/main:<old head> origin rebase/YYYY-MM-DD:reckless/main`. The
   checks belong to the commit, so the push meets the rule. Then rebase any open `fix/*` branches onto the new
   `reckless/main`.

   If GitHub still refuses the push, switch the ruleset's enforcement off for that one push and straight back on
   (the owner's standing approval): `gh api -X PUT repos/reckless-technology/kictium/rulesets/<id> -f
   enforcement=disabled`, push, then the same call with `enforcement=active`. Check it reads `active` again
   (`gh api repos/reckless-technology/kictium/rulesets/<id> --jq .enforcement`), and say in the rebase's issue that
   it was switched off and for how long.
6. Install. Comment on the rebase's issue with the old and new upstream base, the number of our commits and the test
   results.

## Building

As for KiCad (dev-docs.kicad.org, "Building on Linux"), with clang-20. We configure with
`-DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/opt/kicad-reckless -DKICAD_VERSION_EXTRA=reckless
-DCMAKE_C_COMPILER=clang-20 -DCMAKE_CXX_COMPILER=clang++-20 -DKICAD_BUILD_PNS_DEBUG_TOOL=ON
-DKICAD_BUILD_PEGTL_DEBUG_TOOL=ON` and set `CMAKE_INSTALL_RPATH` to the prefix's `lib` and
`lib/kicad/plugins/3d`, so the programs run without wrapper scripts.

The experimental Vulkan render engine (`common/rhi/`, "RHI Vulkan (Experimental)" in Preferences > Common >
Graphics) is only compiled when the Vulkan headers and `glslc` are present (Ubuntu: `libvulkan-dev`, `glslc`). We
build it in (#40); OpenGL stays the default canvas, and the engine loads the system Vulkan library only when selected.
Overlay items drawn at one depth, as the measure tool draws its label and the shadow behind it, keep the order the
OpenGL canvas gives them, nearer first and the one drawn first on top (#122): `GAL_MODERN::assignSlicesByOrder` gives
each range beyond the retained layers a slice of its own, where they had all clamped to one and the last drawn won.

### macOS: the Python environment comes before configuring

The `qa_cli` suite runs the interpreter CMake found when the tree was configured, recorded in the cache as
`PYTHON_EXECUTABLE`, and `ctest` invokes that exact path. What is on `PATH` when the tests run makes no difference.
So create the Python environment the suite needs *before* configuring, as the `macos` CI job does:

```
python3 -m venv <venv>
<venv>/bin/pip install -r qa/tests/requirements.txt pytest-xdist
export PATH="<venv>/bin:$PATH"
```

Configure after that. A tree configured first picks up the system or Homebrew interpreter instead, and `qa_cli` then
fails in hundredths of a second with `No module named pytest`, however the environment is set up afterwards. The way
back from that is to reconfigure with `-DPYTHON_EXECUTABLE=<venv>/bin/python3`.

### macOS: run from the build tree with `KICAD_RUN_FROM_BUILD_DIR`, or install

An editor's bundle in the build tree (`pcb/kictium-pcb.app` and the others) is not a finished application. It holds
only the editor's launcher: every kiface is built into the main bundle, `kicad/Kictium.app`, and the install step
assembles the application, moving each editor's bundle into `Kictium.app/Contents/Applications` and copying in the
libraries it needs. Opened from the Finder or with a plain `open`, a build-tree bundle looks for its kiface in its own
`Contents/PlugIns`, finds none, and says "Application cannot start" (#490). Upstream is built the same way
(dev-docs.kicad.org, "Building on macOS"), so this is not a fault.

To run from the build tree, set `KICAD_RUN_FROM_BUILD_DIR`, which sends the kiface lookup to the main bundle and the
data lookup to the tree:

```
KICAD_RUN_FROM_BUILD_DIR=1 <build>/pcb/kictium-pcb.app/Contents/MacOS/kictium-pcb
open --env KICAD_RUN_FROM_BUILD_DIR=1 <build>/pcb/kictium-pcb.app
```

Otherwise install, and run what the install puts together:

```
cmake --install <build>                      # to the prefix the tree was configured with
cmake --install <build> --prefix <folder>    # or anywhere else
```

kicad-mac-builder's toolchain file sets the configured prefix (its `build/kicad-dest`). Either way the whole
application lands in that one folder: `Kictium.app`, the links to the editors beside it, and the source offer and
notice at its root. Until #490 only the data followed `--prefix`, and the bundle steps still wrote to the configured
prefix.

### Windows: point `PYTHON_EXECUTABLE` at an environment with the test packages

A vcpkg build finds vcpkg's own interpreter (`<vcpkg_installed>\x64-windows\tools\python3\python.exe`), which has no
pytest, so `qa_cli` fails with `No module named pytest`. The suite only runs `kictium-cli` and imports nothing from the
build, so any Python 3 will do, as the `windows` CI job shows with the runner's own:

```
python -m venv <venv>
<venv>\Scripts\python.exe -m pip install -r qa/tests/requirements.txt pytest-xdist
cmake -B <build> "-DPYTHON_EXECUTABLE=<venv>\Scripts\python.exe"
```

Reconfiguring an existing tree that way rebuilds nothing. If every test that uses `tmp_path` fails with
`PermissionError: [WinError 5] Access is denied: '...\Temp\pytest-of-<user>'`, an elevated run left that folder owned by
Administrators: delete it from an elevated shell, or set `PYTEST_DEBUG_TEMPROOT` to another folder for the run.

### macOS: a bundle changed in place keeps the icon it first ran with

macOS caches an application's icon, for the Dock and for the app's alerts, against the bundle directory. Changing files
inside `Contents/` does not change the directory's own modification time, so a bundle that has run once keeps the icon
it had then, whatever its `Info.plist` and `.icns` now say. Re-registering it with `lsregister -f` does not clear that;
touching the bundle directory does (#251):

```
touch <bundle>.app
```

That is the one way found to reproduce what was seen on 2026-11-29, when Kictium's Dock icon and alerts were still
KiCad's although its art and `CFBundleIconFile` were Kictium's. Neither the old bundle id (`org.kicad.kicad`, shared
then with every KiCad build) nor a new bundle put where a KiCad one had run brings it back. It shows only for bundles
changed in place. A build tree's bundles are, since CMake makes each directory once, at configure time, and only updates
what is inside. An install makes its bundle directories afresh each time, so an installed Kictium shows its own icons:
on 2026-12-12 the project manager showed Kt in the Dock, and the PCB editor its own icon in the Dock and in an alert.

### Warnings are errors

`KICAD_WERROR` (cmake/Warnings.cmake) makes every compiler warning in KiCad's own code an error, through CMake's
`COMPILE_WARNING_AS_ERROR` target property (CMake 3.24 or newer), so configure-time feature checks are not affected.
It is ON by default with Clang and MSVC and OFF with other compilers; `-DKICAD_WERROR=OFF` turns it off. Code under
`thirdparty/` keeps its own flags. The warnings are upstream's set (`-Wall` and the extras in `cmake/Warnings.cmake`)
plus `-Wextra` and `-Wpedantic` (#6), applied once at the top level to all of KiCad's own C, C++ and Objective-C++
(#46), so `qa/`, `3d-viewer/`, `calc/` and the libraries are checked too. A warning is fixed at its cause,
not silenced with a pragma or a `-Wno-` flag. Upstream changes can introduce a warning when `reckless/main` is
rebased: fix it in that rebase.

MSVC builds KiCad's own C++ at `/W4 /permissive-` (#43). Upstream's `/Wall` and its list of 37 `/wd` exceptions are
gone, and there is one exception left, `/wd4251`. C4251 ("needs to have dll-interface") warns when an exported class
has a member or base of a type that is not exported, such as a standard-library container. It matters only when
modules are built with different toolsets or C runtimes. Every KiCad module is built in one configure, with one
toolset and the dynamic CRT, which is where Microsoft documents C4251 as safe to ignore. The one pragma is a `#pragma
warning( disable : 4324 )` between `push` and `pop` around `qa/tests/common/test_ki_any.cpp`'s `X3`, whose
over-alignment is what that test tests.

The opt-in tools are inside the checks too (#78). `KICAD_BUILD_PNS_DEBUG_TOOL` (`pns_debug_tool` and the
`qa_pns_regressions` test) and `KICAD_BUILD_PEGTL_DEBUG_TOOL` stay OFF in CMakeLists.txt, as upstream has them, and our
Linux build turns them on with `-DKICAD_BUILD_PNS_DEBUG_TOOL=ON -DKICAD_BUILD_PEGTL_DEBUG_TOOL=ON`, so a warning in
their code fails that build like any other, on MSVC as well as clang.

## Formatting

The whole tree is formatted, not only changed lines (#567): every file `.gitattributes` marks
`format.clang-format-kicad` (C, C++ and Objective-C++; not `thirdparty/`, not generated files), with clang-format
23.1.5, the one pinned version, and the tree's `_clang-format`.

- **The check is whole files**: `tools/check_format_tree.sh` checks the tree (CI's `checks`, on every event), and
  `--staged` checks the staged versions (the pre-commit hook). A changed-lines check would disagree with it: formatting
  a range that covers part of an aligned block can come out aligned differently from the whole file.
- **Format whole files**: `clang-format -i --style=file <file>...` on each file a change touches.
- **A branch from before the reformat** crosses it in three steps: format the files it changes with the same binary and
  commit that alone, rebase onto the reformat, and the formatting commit falls away where it matches. A reformat of
  another tree, such as an upstream tip before a rebase onto it, is checked with `tools/reckless/check_format_only.py
  <before> <after>`, which finds any file whose tokens changed.

## CI

`.github/workflows/ci.yml` and `weekly.yml`. Which jobs run on which machines, what runs on a pull request, by hand
and on a push to `reckless/main`, the documentation-only skip and how runs supersede each other are in `ci.yml`'s
header, the one place they are kept; this section keeps what the header leaves out.

- **Documentation or whitespace alone builds nothing** (#563): the rules of what counts are in the docstring of
  `.github/scripts/classify-changes.py`, and `.github/scripts/test_classify_changes.py` tests them. `NOTICE` and
  `LICENSE*` are not documentation: the configure reads them into the installer's license text.
- **Weekly** (`weekly.yml`, Saturday 03:17 UTC, and by hand, on GitHub's hosted runners): CodeQL, a build with the
  newest GCC, AddressSanitizer with UndefinedBehaviorSanitizer, ThreadSanitizer and valgrind. Report only.

What the header does not say about the toolchains:

- `linux`: `KICAD_WERROR` defaults on under clang, so warnings are errors.
- `windows`: Visual Studio Build Tools 2026 with MSVC 14.52, the same compiler as the hosted `windows-2025-vs2026`
  image; `/W4` with warnings as errors (the MSVC default); vcpkg at a pinned tool commit (`VCPKG_COMMIT`), its binary
  archives kept on the machine. It builds `RelWithDebInfo`'s optimization with no debug information
  (`CMAKE_MSVC_DEBUG_INFORMATION_FORMAT` empty: no `/Z7` or `/Zi`, no `/DEBUG` link); see "Windows debug information"
  below.
- `macos`: the job sets `DEVELOPER_DIR` to the machine's Xcode for itself (the machine's own `xcode-select` stays on
  the Command Line Tools, which other repositories' jobs use), so it compiles with Xcode's Apple clang and SDK, and
  `KICAD_HOUSE_THEME` finds Xcode's `actool` for the accent color. It sets `KICAD_WERROR=ON` explicitly. Its deployment
  target is 15.0 (`MACOS_MIN_VERSION`), whatever the machine runs.

Caches: every job keeps everything on the machine that runs it, shared by every branch, so nothing is restored from
or saved to the Actions cache, and each install step installs only what is missing:

- `linux`: the ccache in the runner's home (`~/.cache/ccache/kictium`, 20 GB cap), outside the workspace. (On
  2026-11-30 a hosted pull request restored a full 1 GB Linux ccache and hit only 43 % of calls, one reason for #581.)
  The build compiles 1,903 of its 3,815 translation units against a precompiled header, and each build regenerates the
  header. Without `-Xclang -fno-pch-timestamp` (in the job's `CMAKE_CXX_FLAGS_RELWITHDEBINFO`) its bytes differ every
  time, and ccache hashes them into every compile that uses it, so those compiles missed at identical sources (1,891
  hits and 1,910 misses of 3,801 on three runs, #610). The job's `CCACHE_SLOPPINESS` also carries `include_file_mtime`
  and `include_file_ctime`, since the configure writes `config.h` in every run. Check a change to the flags or the
  precompiled headers with two builds from nothing at one commit and `CCACHE_DEBUG=1`: a compile that misses twice
  differs in its `.ccache-input-text` at `### pch_hash`.
- `windows`: ccache (a pinned release, `C:\ci-tools\ccache-<version>`) and vcpkg (`C:\vcpkg` at `VCPKG_COMMIT`), each
  installed once; the ccache (20 GB cap), the vcpkg binary archives and the build tree beside the checkout, in the
  runner's work directory (`<runner>\_work\kictium\{ccache,vcpkg-archives,build}`), which the machine's antivirus
  does not scan. A failed vcpkg port's logs are in `C:\vb` until the job copies them out.
- `macos`: any macOS runner (#1019). On a runner with the data SSD, in `/Volumes/reckless-data/kictium-ci/`; on any
  other, in `~/kictium-ci/`, whose first run builds from nothing. Kept there: the ccache (20 GB cap), nng 1.x,
  kicad-mac-builder with its wxWidgets and ngspice, and the build tree. The last two are named for the wxWidgets fork's
  commit, kicad-mac-builder's, the deployment target and Xcode's build number, so a change of any starts new ones and
  deletes the old.
  Homebrew installs only formulas that are missing and never upgrades one (other repositories' jobs use them).
  The machine's maintenance does upgrade them, so the build tree records the version of each formula in the job's
  `FORMULAS` and of all they depend on, and `.github/scripts/check_kept_tree.py` deletes a tree whose record differs or
  is missing (#771). CMake caches some libraries by a versioned path, which an upgrade removes. The rest are worse:
  their paths stay, and Homebrew's headers carry the time they were packaged, so ninja keeps the objects built with the
  old ones.
  The precompiled header is linux's fault too, and has linux's fix (#635): `-Xclang -fno-pch-timestamp` in the job's
  `CMAKE_CXX_FLAGS_RELWITHDEBINFO`, and `include_file_mtime` and `include_file_ctime` in its `CCACHE_SLOPPINESS`.
  Without them the Build step hit 0 to 0.5 % of its calls. Two builds from nothing at one commit and one path, of
  kicommon's header and 60 of its objects, hit 91 of 152 calls without them (the header and the 60 missed) and 152 of
  152 with them. Builds at two paths differ in the header's bytes by the build directory's path; the job's never
  changes.
- `linux` and `macos` run ccache in depend mode (`CCACHE_DEPEND`, #828): every result is keyed by the compile's own
  dependency file, never by preprocessed text alone. A precompiled header records its inputs' sizes, and two headers
  that differ only in a comment preprocess the same, so in the default mode a branch got another branch's precompiled
  header and its first object failed with "has been modified since the precompiled header was built".
- A run by hand with `fresh` deletes the kept windows and macos build trees first; the caches stay. A kept tree keeps
  its CMake cache, so every configure passes every setting.
- A run by hand with `linux` off runs `changes` and `macos` alone (#995), and `windows` too when `windows` is on: use
  it for a pull request whose own run covers Linux, which it must anyway, since the ruleset reads the newest `linux`
  check on the head. `checks` and `linux` are required and a skipped run counts as passing, so their names are
  expressions: a job skipped by its `if` posts the expression's text unevaluated, never `checks` or `linux`, so it
  cannot mask a red pull-request run.
- **`windows` runs once a night on `reckless/main`, not per pull request (#1061)**, at 02:00 in California. It is off
  in a run by hand unless asked for. Per-pull-request Windows runs took 1,258 of the 1,776 minutes the one Windows CI
  machine worked on 2026-12-22, and other repositories' Windows jobs waited up to three hours behind them (the owner's
  decision, 2026-12-22). No pull request waits for a Windows run. A red nightly run gets an issue the same day, and
  its fix goes ahead of other work; `windows` by hand is for proving that fix on its branch.
- **Which pull requests wait for the `macos` run before merging (#1044)**: every one that touches compiled code, CMake
  outside `qa/tests/ui/`, or a workflow. One that changes only Linux-only UI test files (`qa/tests/ui/`, which its
  `CMakeLists.txt` leaves out off Linux) or documentation merges on its green pull-request checks and a local Linux run
  of its cases: neither builds nor runs on Windows or macOS.

`ci.yml` no longer uses the Actions cache, so it asks for no `actions: write` permission;
`.github/scripts/prune-caches.sh` is left for a workflow that does.

Windows debug information (#426). Until 2026-12-05 the job compiled with `/Zi`, which ccache refuses, so not one
Windows compile was cached and a cold build ran past its step limit. With `/Z7`, which ccache takes, the object set
filled the 3 GB cache before the build ended (run 47467673346: 3.0 of 3.0 GB, 268 cleanups, an estimated 8 GB in all),
and links running side by side failed with LNK1102, out of memory. The Windows share of the 10 GB is about 3.7 GB:
the Linux, macOS and vcpkg entries take about 2.5 GB, and an old and a new Windows ccache coexist until the prune.
Only a build with no debug information fits a warm cache in that share, and with no debug information for the
linker to merge there is no LNK1102 risk. The price is symbols: a Windows crash stack comes from stackdbg on a local
build, not from CI.

Every Linux job's apt calls retry (`Acquire::Retries=5`, 60-second timeouts), because run 46425132873 failed in
"Install dependencies" on 503s from the Ubuntu security mirror. The dependencies action installs only the packages
that are missing, so on our machines, which keep them, it does not touch apt at all.

On our machines (#602, measured 2026-12-10, job start to completion; macOS on a proof branch with `KICAD_HOUSE_THEME`
off, since the Mac had no Xcode):

| Job, minutes | Cold (nothing kept) | Warm, same sources | Warm, a batch's changes (Windows 285 compiles, macOS 324) |
|---|---|---|---|
| `windows` | 154.8: vcpkg 79.4, build 70.3, tests 3.9 | 4.8: build 0.4, tests 3.6 | 11.5: build 7.3, tests 3.5 |
| `macos` | 15.6: build 11.6, tests 3.7 (wxWidgets and ngspice 3.2 more, once) | | 5.1: build 1.6, tests 3.2 |

With Xcode and the theme on (measured 2026-12-11): `macos` cold for the new compiler and SDK, 18.8 min (wxWidgets
and ngspice 3.0, build 11.7 with 3,652 of 3,670 compiles missing, tests 3.7); warm with the same sources, 3.6 min
(build 2 s, tests 194 s). `windows` warm with the same sources, 4.5 min.

A warm run's test step is about one test long: `qa_pcb_drc_check_board` and `qa_pcb_other` take 210 s each on Windows
and `qa_pcb_ipc2581` 190 s on macOS, with everything else finished beside them.

The `qa_pcb` cases that assert a processor-time limit (`qa/tests/pcb/CMakeLists.txt`, `add_pcb_timing_case`) are
`qa_pcb_timing_*` entries with `RUN_SERIAL`, as the UI suite's timing cases are (#608): beside every other test
program a thread's processor time grows with its neighbors' use of the shared caches and memory (#617). `qa_pcb_other`
excludes them, so each runs once; a new case with a time limit is added there, and its margin is not widened.

None of the last 50 runs on `reckless/main` passed as a whole, while the Windows test step was `continue-on-error`.
Since #426 it gates `windows`, as the test step gates `linux`.

The UI smoke suite gates pull requests on Linux. It runs in three shards, the `linux-ui` jobs, each running every third
case beside `linux-tests` (#985). A failing picture fails its shard, and so `linux`, the required check, which passes
only when every Linux job did. Each shard uploads its differences as the `linux-ui-<shard>-output` artifact.

To reproduce a CI Linux UI failure locally:

    env -u DISPLAY -u WAYLAND_DISPLAY ctest -L ui -j 8 --output-on-failure

`env -u DISPLAY -u WAYLAND_DISPLAY` stops the suite reaching a real display. No `xvfb-run` is needed: every case starts
its own Xvfb, and the cases share nothing, so `-j` runs them side by side (CI uses one per hardware thread; leave `-j`
off to run them one at a time).

The references are pictures of the house look, so configure the build as CI's linux job does
(`.github/workflows/ci.yml`): `-DKICAD_VERSION_EXTRA=reckless -DKICAD_BUILD_QA_TESTS=ON`, with its compiler and its
`CMAKE_CXX_FLAGS_RELWITHDEBINFO`. `KICAD_VERSION_EXTRA=reckless` sets `KICAD_HOUSE_THEME` and `KICAD_HOUSE_FONTS`
on only at a build tree's first configure, because `option()` caches its value: a tree first configured without it
keeps both off, so then pass `-DKICAD_HOUSE_THEME=ON -DKICAD_HOUSE_FONTS=ON` too, and check them in `CMakeCache.txt`.
Without the house look every case fails at its first wait, the old-format bar not drawn in its color. A fresh tree also
needs two targets the default build leaves out, or error dialogs cover the canvas:

    ninja resources/images.tar.gz api/api_schema_build_copy

A build with `-DNDEBUG`, CI's among them, writes no `wxLogTrace` output, so `WXTRACE` adds nothing to an editor log
there.

## Commits

Every commit in `reckless/main` is authored and committed by one identity, Jonny Reckless
<jonny@recklesstechnology.com>. Set it in each clone (`git config user.name` and `user.email`) and turn the hooks on
once per clone with `git config core.hooksPath .githooks`. Two drop-ins check the identity:
`.githooks/pre-commit.d/10-reckless-identity` refuses a commit whose author or committer is anyone else, and
`.githooks/pre-push.d/10-reckless-identity` refuses a push carrying such a commit, which catches a rebase or
cherry-pick, since those run no pre-commit hook. Commits already on a remote-tracking branch, upstream KiCad's among
them, are not checked.

Export to Altium Designer (#273): `File > Export > Altium Designer Project...` in the project manager and both editors,
and `Library as Altium...` in the symbol and footprint editors; `kictium-cli {sch,pcb,project} export altium`. What is
written, the known losses and the tests are in `docs/reckless/altium-export.md`; nothing has yet been opened in Altium
Designer.

## Program names (#450)

The programs are `kictium` (the project manager), `kictium-cli` and one short name per editor: `kictium-sch`,
`kictium-pcb`, `kictium-gbr`, `kictium-dws` (drawing sheet editor), `kictium-calc` and `kictium-fp`. The kiface modules,
icons, launchers, CMake targets (`sch`, `pcb`, `gbr`, `dws`, `calc`, `fp`, `qa_sch`, `qa_pcb`, `qa_gbr`) and settings
files (`sch.json`, `pcb.json` ...) follow, and so do the source directories (`sch/`, `pcb/`, `gbr/`, `dws/`, `calc/`,
`fp/`, #457) and their test directories (`qa/tests/sch/`, `qa/data/pcb/` ...). The C++ class and file names keep the
old names, and so do the identifiers inside the code (the kiface names).
The action and tool names begin with the short names too (`pcb.InteractiveRouter.SingleTrack`, `sch.EditorControl...`,
`gbr.`, `fp.`, `dws.`; #457). A hotkey file, a legacy hotkey file or a toolbar setting saved under the earlier names
(`pcbnew.`, `eeschema.`, `gerbview.`, `cvpcb.`, `plEditor.`) loads under the current ones
(`MigrateActionName`, tested in `test_renamed_actions.cpp`): the file is written under the current names
the next time it is saved, and a key saved under a current name wins over one saved under the earlier name.
`ACTION_MANAGER::FindAction` also finds an action by its earlier name, for scripts and the IPC API.
A settings file under its earlier name is copied to the new name on first run (`JSON_SETTINGS::MigrateRenamedFile`).
