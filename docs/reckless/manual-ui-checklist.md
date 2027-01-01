# Manual UI checklist

A short script for a person to run by hand before a release, on Linux, Windows and macOS, in well under an hour per
platform. It covers **only what the automated tests cannot reach**: the feel of real input, native menus, the
operating system's own key handling, high-DPI placement, first-run flows and packaging. The scripted checks are not
repeated here; they belong to the automated UI smoke suite (#195) and to the unit tests.

Issue: #196, part of #133 (the Altium-style behavior) and #173 (the Kictium release). The behavior being checked is
specified in [`altium-style.md`](altium-style.md) and [`kictium-release.md`](kictium-release.md).

## Before you start

- **When:** on the release candidate's packages, built by CI, not on a developer build. Run it again on any platform
  whose input, menu, window or packaging code changed since the last pass.
- **Fresh configuration.** Start from a scratch user configuration, or move the real one aside, so the first-run items
  see a first run. Never delete the real one.
- **Altium-style only.** Kictium has one way of working, the Altium-style one (#208): there is nothing to choose, and
  nothing to switch back to. A fresh configuration starts in it.
- **Demo files:** `demos/pic_programmer` (2 copper layers) and `demos/video` (4 copper layers, thousands of tracks,
  for anything about speed). Use a copy, not the checkout, and do not save over the originals.
- **Kictium items** (marked *Kictium*) apply to the Kictium packages. Skip them on a build without the product
  branding and write "n/a" in the result.
- **Altium items** (marked *Altium*) need Altium Designer on the same machine. Skip them where it is not available.
- **Keys** are written `Ctrl`; on macOS read it as `Cmd` where the item says so. "Bare key" is a key with no
  modifier, written like `3`.
- **By design.** Where a check might look like a failure but is a deliberate difference from Altium, the item is
  followed by a *By design* note. Do not report those.

### Recording a result

Copy this table into the release pull request, one per platform. Use `pass`, `fail #issue`, `n/a` or `skip: reason`.
Open an issue for each failure and link it.

```
Platform: <Linux | Windows | macOS>   OS version: <...>   Display: <scale factor, one or two screens>
Build: <package name and version, commit>   Tester: <name>   Date: <YYYY-MM-DD>

| Item | Result | Note |
|------|--------|------|
| 1.1  |        |      |
| ...  |        |      |
```

## 1. First run and settings (fresh configuration)

1.1. Launch the application for the first time → the start wizard appears, with the product's name and version in its
     title and welcome text.
1.2. Step through the wizard to the end → it finishes, the project manager opens, and no error dialog appears.
1.3. *Kictium.* With KiCad's own configuration present on the machine, reach the wizard's settings step → it offers
     "Import settings from a previous version", lists KiCad's directory labeled "KiCad", and does not import
     anything until you choose it.
1.4. *Kictium.* Choose a KiCad directory and import → the settings arrive (a changed grid or color you set in KiCad is
     present) and KiCad's directory is unchanged (check modification times).
1.5. Open Preferences > Hotkeys → there is no selector for a way of working; the list shows the Altium-style keys, and
     the Mouse and Touchpad page already shows wheel scroll, `Ctrl`+wheel zoom and middle-drag zoom, with no info bar
     on the first start.
1.6. With a configuration from before the preset existed (`input.is_mouse_preset_applied` false in
     `kicad_common.json`, KiCad's own wheel settings), start the application → an info bar says the mouse preset was
     applied once, and Preferences > Mouse and Touchpad shows the preset's values.
1.7. Restart the application → the layout and the view preset are kept, and the mouse preset is not announced again.

## 2. Mouse and trackpad feel

Use a real mouse on every platform, and a trackpad on macOS and on any laptop.

2.1. PCB editor, `video`: wheel with no modifier → the view scrolls vertically; `Shift`+wheel scrolls
     horizontally; `Ctrl`+wheel zooms about the cursor, smoothly and without jumps.
2.2. PCB editor, `video`: right-drag → the view pans and the context menu does not appear after the drag; a plain
     right-click on empty canvas still opens it.
2.3. PCB editor, `video`: middle-drag → the view zooms in and out by the drag, not a pan.
2.4. Trackpad: two-finger scroll pans, pinch zooms, and neither lags behind the fingers on `video`.
2.5. Select and drag a footprint in `pic_programmer` → it follows the pointer with no visible lag or stutter, and a
     slow drag leaves no trail or unpainted patch.
2.6. Move the pointer quickly across the `video` board with the heads-up display on (item 5.1) → the cursor readout
     keeps up, with no lag that you can see behind the pointer.
2.7. Schematic editor, `pic_programmer`: hold `Ctrl` and drag a symbol → it does the other of Move and Drag from
     a plain drag (wires follow or not); `Ctrl`+`Shift` drag
     a box selection removes. *By design:* `Ctrl` alone no longer adds to a box selection in the schematic.
2.8. Schematic editor: `Ctrl`+arrow keys nudge the selection by a grid step and `Ctrl`+`Shift`+arrow by ten, each one
     undo step. *macOS:* the arrows work without the system taking the key (Mission Control and Spaces shortcuts off
     for the test, or the key reaches the application anyway).

## 3. Native menus and key equivalents

3.1. *macOS.* Open every top-level menu in the schematic and PCB editors → each opens, the items show `Cmd`
     shortcuts and not `Ctrl`, and no item shows a doubled or garbled shortcut.
3.2. *macOS.* Press a bare-key shortcut shown in a menu, such as `3` for the 3D viewer, with the PCB canvas focused →
     it runs once (the menu text shows the bare key in parentheses, for example "3D Viewer (3)").
3.3. *macOS.* Press `Cmd`+`S`, `Z`, `C`, `V` and `Q` → each does the standard thing, and
     `Cmd`+`Q` asks about unsaved changes.
3.4. *macOS.* Press `F11` and `F12` in the schematic editor → the Properties panel and the selection filter toggle,
     and the system does not take the keys (no Show Desktop or Dashboard). If it does, set the function-key
     behavior in System Settings and note it.
3.5. *Windows, Linux.* Press `F11`, `F12`, `Shift`+`F12` and `F4` → Properties, the selection filter, the Search
     panel and "hide all panels" toggle, and no menu bar accelerator steals a key.
3.6. *Windows.* Press and release `Alt` alone → the menu bar does not grab the focus or swallow the next key.
3.7. Open the View menu in each editor → View > Panels lists the Layer Tab Bar and the Heads-up Display in the PCB
     editor, each with a check mark that matches what is on screen.
3.8. `Shift`+`F5` in the PCB editor → keyboard focus moves between the canvas and the panels in turn, and back to the
     canvas; the same in the schematic editor.

## 4. Key sequences

The key sequences are typed one key after the other (`P` then `T` for a track, `T` then `G` then `A` for refilling
all zones). After a short pause the hint shows the next keys.

4.1. PCB editor: `P`, `T` quickly → Route Single Track starts at once, with no hint shown.
4.2. PCB editor: `P`, wait about a second → the hint lists the Place menu's letters, with each action's own hotkey in
     the right-hand column; then press `T` → Route Single Track starts, not another command that happens to start
     with `T`.
4.3. *macOS.* The same: `P`, wait, `V` → a via is placed, and the type-select of the native menu never swallows a
     key. The hint is a window next to the pointer and the editor's title bar stays active (the window does not take
     focus).
4.4. *macOS.* With the hint showing: `Esc` hides it and ends the sequence; a click on an enabled row runs it; a click
     outside runs nothing; switching to another application cancels it.
4.5. *macOS.* The hint's hotkey column reads `Cmd+`, never `Ctrl+`, and disabled rows are dim. With a dark theme, the
     highlighted row is distinguishable by brightness.
4.6. *Windows, Linux.* The hint appears as a menu at the pointer; typing the underlined or listed letters descends
     and runs, and `Esc` closes it with nothing run.
4.7. Type `P`, `W` in the schematic editor → the wire tool starts; `T`, `G`, `A` in the PCB editor → all zones refill
     (watch the status bar).

## 5. Routing with the keys only (PCB editor, `pic_programmer`)

Use only the keyboard and the mouse button, no menus and no toolbar.

5.1. `Shift`+`H` → the heads-up display shows at the top left of the canvas, with the cursor X and Y, the delta, the
     active layer in its color, grid and snap, and the net and reference under the cursor.
5.2. Start a track with `P`, `T` on a pad → the display adds a routing line (corner mode, router mode, width, via
     size, layer pair, length) that changes as you route.
5.3. While routing press `3` → the track width steps to the next in the list, and the routing line shows the new
     width. `4` steps the via size.
5.4. While routing press numpad `+` → a via is placed and the active layer changes to the next one; the track
     continues on the new layer.
5.5. Press `Shift`+`R` → the router mode cycles (highlight, shove, walk-around) and the routing line says which.
5.6. Press `Space` → the corner turns from the other end; `Shift`+`Space` cycles the corner style.
5.7. Press `1` → look-ahead toggles, and the routing line shows it.
5.8. Press `Shift`+`W` and `Shift`+`V` → the track width and via size lists appear at the pointer and a choice applies.
5.9. `Ctrl`+click (`Cmd`+click on macOS) on a pad of the same net → the router attempts to finish the route there.
     *macOS:* `Cmd`+click is not taken as a right-click.
5.10. Complete a two-layer route from one pad to a pad on the other side using only `3`, numpad `+`, `Shift`+`R` and
      `Ctrl`/`Cmd`+click → the route finishes, a via is where the layer changed, and design rules show no new
      violation (Inspect > Design Rules Checker, no new errors).
5.11. With no command running, press `Insert` → the delta in the display zeroes at the cursor; `Shift`+`G` toggles
      the display following the cursor.
5.12. With no command running, click a track and press `Tab` → its whole routed connection is selected, as far as the
      pads; `Tab` again → the pads at its ends are added; again → back to the one track; again → the connection.
      With nothing selected `Tab` does nothing, and the canvas keeps the keyboard focus.
5.13. Select a 0.2 mm track running close beside a track of another net, where the netclass gives 0.4 mm, and choose
      Route > Retrace Selected (`U`, `C`) → the track is 0.4 mm and its neighbor has moved aside; one `Ctrl`+`Z`
      puts both back. Lock the neighbor and retrace again → the track is left as it was and selected, and the info
      bar says there is no room to push its neighbors aside.
5.14. Route a differential pair at 0.2 mm, 0.2 mm apart, with a 45° turn, where the netclass gives 0.25 mm and a
      0.3 mm gap. Select one segment of one member and choose Route > Retrace Selected → both members are 0.25 mm,
      0.3 mm apart along the whole pair and through the turn, each still on its pads; one `Ctrl`+`Z` puts the pair
      back.
5.15. On a four-layer board whose stackup puts prepreg between F.Cu and In1.Cu, start a route on F.Cu, press
      `Ctrl`+`L` and choose In1.Cu, so a via is on the cursor. Press `6` → the heads-up line steps Thru,
      Blind, Micro and back, and the via drawn on the cursor changes size where the rules give micro vias their own;
      press `8` → a menu at the cursor lists the same three, the current one ticked, and choosing one sets it. With
      no via on the cursor `6` and `8` do nothing; with no route `6` starts a differential pair and `8` the pair
      tuner.

*By design:* the routing line's look-ahead toggle (`1`) is for the session and does not change the stored setting.

## 6. Views, layers and draw order (PCB editor)

6.1. *Kictium.* In the Appearance panel's View selector, choose "Kictium Standard 2D" on `video` → pours draw opaque,
     with the layers in their preset colors.
6.2. Choose "Kictium Transparent 2D" → the copper beneath a pour shows through, and the board outline and silkscreen
     are slightly translucent. *Altium:* open the same board and view configuration in Altium; the colors and the
     look of the pours match closely. Differences in text rendering or antialiasing are expected.
6.3. A new project opens in Transparent 2D, and an existing project that stores opacities keeps its
     own.
6.4. Stack draw order, viewed from above: set the active layer to the bottom copper → it draws on top of the others,
     and the rest keep their stack order, front technical layers over copper top to bottom over the back ones.
6.5. Flip the board (the View menu's flip, or `Ctrl`+`F`) and repeat → the order reverses, and the new active layer is
     on top. *By design:* the technical layers of the active side no longer jump forward under the active layer.
6.6. Through-hole pads and through vias stay visible when a single copper layer is shown in single-layer mode
     (`Shift`+`S` cycles the modes) → they are not dimmed away. `[` and `]` change the dimming of the other layers.
6.7. Press `L` → the Appearance panel shows and its Layers tab has the focus; press `L` again in the panel → the
     focus returns to the canvas. `Ctrl`+`D` does the same for its Objects tab.
6.7a. Apply two layer presets in turn, then hold `Ctrl` (the Control key on macOS) and tap `` ` `` → the layer-preset
     switcher opens; releasing `Ctrl` applies the selection. `Ctrl`+`Tab` steps the document tabs instead.
6.8. The layer tab bar under the canvas lists one tab per visible layer in stack order; click one → that layer
     becomes active, with its tab bold and underlined (distinct from the others by brightness, not by color alone).
6.8a. Right-click a tab → Layer Tabs options → the color boxes of the electrical, mechanical and other layers and
     Draw Current Layer Name Bold are all checked. Uncheck them → the tabs lose their boxes and close up, and the active
     tab is still told by its lighter background and underline.

## 7. In-place editing (schematic editor)

7.1. Select a text field of a symbol in `pic_programmer` and press `F2` → a borderless edit box opens over the text,
     at its exact position and size, with the text selected.
7.2. Click a selected label, pause, and click again → the same box opens; two quick clicks open the normal dialog
     instead.
7.3. Type a new value and press `Enter` → the change commits as one undo step ("Undo" removes it in one step).
7.4. Open the box and press `Esc` → the change is abandoned and the selection clears.
7.5. Open the box, change the text and click outside → the change commits. *By design:* Altium's click outside
     abandons; here a click outside commits a changed text (an unchanged one just closes).
7.6. Press `Tab` in the box → nothing happens. *By design:* `Tab` does not move to the next field.
7.7. Place a label, then another with a trailing number (`D0`) → the next label of that kind repeats with the number
     incremented and no dialog; `Tab` while it is on the cursor opens its dialog.

## 8. 3D viewer

8.1. In the PCB editor, press `3` → the 3D viewer shows with the board, in the same window arrangement as last time.
8.2. Orbit with a left-drag, pan with a right-drag, then press `2` in the viewer → the viewer hides, the PCB editor is
     raised and takes the keyboard, and the editor canvas follows the pointer (this was the macOS fault in #175).
8.3. Press `3` again → the viewer returns with the camera exactly as you left it (angle, zoom, position).
8.4. Close the viewer with its close button → it hides rather than being destroyed, and `3` brings it back with the
     same camera.
8.5. In the viewer: `0` top view, `9` an exact quarter turn about Z, `8` isometric, `Ctrl`+`F` flips the board,
     `PgUp` and `PgDn` zoom.
8.6. Edit the board in the PCB editor with the viewer open, then switch to it → the 3D view shows the change (live
     refresh); load a different board in the editor with the viewer hidden, then press `3` → the viewer shows the new
     board.
8.7. In the footprint editor, press `3` → the viewer opens for the footprint.
8.8. Preferences > Common, Rendering Engine → every choice's label is shown in full (no truncation of "RHI Metal
     (Experimental)" on macOS), and the choice applies after a restart.

## 9. High-DPI and Retina placement

Use a scale factor above 100 percent (Windows 150 or 200 percent, a Retina Mac, or a scaled Linux display). On a
second display with a different scale, repeat 9.1 to 9.3 on each.

9.1. The in-place edit box (item 7.1) sits exactly over the text it replaces and is the same height as it, with no
     offset after zooming the canvas in and out.
9.2. The key-sequence hint, the width and via popups and the grid list appear next to the pointer, fully on the
     screen, clamped at the screen edges and not on another display.
9.3. The heads-up display and the layer tab bar draw crisply, with their text and their swatch not blurred or
     clipped, and the display does not move when the canvas is zoomed.
9.4. Drag the window between two displays of different scale → the canvas redraws at the right scale and the pointer
     stays on the object under it.

## 10. Altium-style conventions to compare (*Altium* where stated)

10.1. *Altium.* With the same board in both, compare the sequence keys for Place, Tools and Route → the same letters
      reach the same commands; differences listed in the design note's mapping tables are by design.
10.2. The toolbars' drawing group in each editor follows the Active Bar's order as drop-downs, and every action
      KiCad's own toolbar had is still reachable.

*By design (do not report):* KiCad's bare letters are given up to the sequences; Properties with nothing
selected is not built; differential-pair keys are not built.

## 11. Packaging and installing beside KiCad (*Kictium*)

Install on a machine that already has a KiCad of the same base version, with its own settings.

11.1. Install Kictium → the installer finishes with no error, shows the GPL license and the source offer, and does not
      remove or change KiCad's entries.
11.2. Both applications appear in the application menu, the Start menu or the Applications folder under their own
      names and icons, and each opens its own files by the right program (`.kicad_pcb` opens with the program you pick,
      and Kictium's file-type icons are its own).
11.3. Run Kictium, change a setting and quit; then run KiCad → KiCad shows none of the change. The reverse: change a
      setting in KiCad, then run Kictium → no change.
11.4. Open a project in each in turn, save it, and open it in the other → it opens with no warning about the file's
      format, and both save the same format.
11.5. Look in KiCad's configuration and documents directories after all this → no Kictium file is in them, and
      nothing of KiCad's has been modified except by KiCad.
11.6. Uninstall Kictium → KiCad still starts and keeps its settings, and Kictium's own settings stay unless you asked
      for removal.

## 12. About box, notices and version strings (*Kictium*)

12.1. Help > About → the product name is Kictium, with its own version and its base KiCad version both shown, and
      "Based on KiCad" with a link to KiCad's source.
12.2. The About box credits KiCad's developers and shows the GPL; the Help menu has no donate link.
12.3. Help > Report a Bug → opens this repository's issues, not KiCad's tracker.
12.4. The installed program files include `NOTICE` and the `LICENSE*` files, and `NOTICE` states that the work is
      modified, the date, that the KiCad project does not endorse it, and the release tag's source URL.
12.5. `kictium-cli --version` (or the CLI's name in the package) prints the same version and "based on KiCad" line as
      the About box.
12.6. Save a PCB and look at its header → the generator reads "Kictium (based on KiCad <base version>)".

## 13. Rules and the design rule check (PCB editor, `pic_programmer`)

See [`rules-editor.md`](rules-editor.md).

13.1. `D`, `R` → the PCB Rules and Constraints Editor opens with the unit in its title; switch the editor's units
      (`V`, `U`), open it again → the title and the values follow the new unit.
13.2. Select a rule, change its value, press OK, open the editor again → the new value is there; do the same and press
      Cancel → the dialog asks before it discards, and the old value stays.
13.3. In the tree choose Defaults and Limits > Pre-defined Sizes, add a track width, press OK → the track width list in
      the toolbar offers it. `O`, `W` opens the editor on the same page.
13.4. `D`, `K` → Board Setup opens, and its tree has no Design Rules branch, no Pre-defined Sizes, Teardrops, Custom
      Rules or Violation Severity.
13.5. `T`, `D` → untick Batch for a check and press OK; run again with `C`, `C` → that check reports nothing.
13.6. Run the check, double-click a Messages row → the board zooms to the violation; hover a violation on the board →
      the heads-up lines name the rule and the measured value.
13.7. In the teardrop dialog (`T`, `E`) follow the link to the defaults → the rules editor opens on Teardrops.

## Count

| Section | Items |
|---------|------:|
| 1. First run and settings (fresh configuration) | 7 |
| 2. Mouse and trackpad feel | 8 |
| 3. Native menus and key equivalents | 8 |
| 4. Key sequences | 7 |
| 5. Routing with the keys only (PCB editor, `pic_programmer`) | 13 |
| 6. Views, layers and draw order (PCB editor) | 8 |
| 7. In-place editing (schematic editor) | 7 |
| 8. 3D viewer | 8 |
| 9. High-DPI and Retina placement | 4 |
| 10. Altium-style conventions to compare (*Altium* where stated) | 2 |
| 11. Packaging and installing beside KiCad (*Kictium*) | 6 |
| 12. About box, notices and version strings (*Kictium*) | 6 |
| 13. Rules and the design rule check (PCB editor, `pic_programmer`) | 7 |
| **Total** | **91** |
