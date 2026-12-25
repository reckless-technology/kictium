# The Altium-style design note: history (frozen)

Frozen on 2026-12-20 (#925) and not updated. This is the design note as it stood when it was split: the design as
planned, the record of how each part was built, and the tables Kictium's keys and menus were made from. **What
Kictium does now is in the reference, [`altium-style.md`](altium-style.md), and where the two differ, the reference
wins.** Section numbers, step numbers, file and line references and figures below are the numbers as they were then.
The text is unchanged; the only edit is a `-history` suffix on the anchors the reference also defines. Code cites the
reference by anchor, and this file only for what the reference does not hold (the mapping tables, what was studied).

---

# Altium-style menus, keys and views on KiCad's functions

Status: written 2026-11-26 against `reckless/main` at `8bc6620158` as a design note, when the work was still called the
interaction profile. **Since 2026-11-29 (#208) Kictium is Altium-style only: there is no switch between ways of
working**, the KiCad-style branches are deleted, and the settings that followed the profile are plain defaults. Sections
below that say "the profile" mean the Altium-style behavior; where they describe the stock (`kicad`) side or the
helper functions that decided between the two, read them as history. Section 5.1 says what stands now. Audience: the
agent (or person) who implements it. Read `RECKLESS.md` first; every rule there applies.

<a id="goal-history"></a>

## 1. Goal

A long-time Altium Designer (and Protel) user should be able to sit down at this build and work from finger memory:
the same menu grouping, the same two- and three-key sequences (`P` `W` places a wire, `P` `T` routes a track,
`T` `G` `A` refills all pours), the same keys inside a command (`Space` rotates, `Shift+Space` changes corner style,
`Tab` edits what is being placed, `Backspace` takes back the last segment), the same way of switching layers and of
looking at a board (layer tabs, a transparent 2D stack, single-layer mode, `2` and `3` for 2D and 3D).

KiCad keeps doing the work. We change how the user reaches a function, not the function. Where KiCad does the same
job in a slightly different way, we map to it and say so; we don't re-implement Altium's engine.

Priorities follow how often the user does a thing, most frequent first:

1. Schematic: place parts, wire them, edit designators and values, drag parts and wires with connections kept, place
   and edit net labels, power ports and ports. Buses now and then. One sheet template, one sheet size.
2. PCB: 2- and 4-layer boards, mostly through-hole, routed entirely by hand. Interactive routing, routing modes,
   layer changes with automatic vias. Views: which layers show, how transparent each kind of object is, how pours
   draw, single-layer mode.
3. 3D view of the board and 3D models on footprints, which the user is doing more of.

### Non-goals

- No Altium file-format, project-model or library-model work here. The importer is separate work.
- No copy of Altium's artwork, icons, splash, help text or dialog designs. We reproduce functional conventions only:
  where a command sits in a menu tree, which key reaches it, what a key does inside a command. Icons stay KiCad's.
  Don't paste Altium resource files, screenshots or documentation text into this repository.
- (Withdrawn 2026-11-29, #208.) There is no stock mode to keep unchanged: Kictium behaves Altium-style everywhere.
- Features with no KiCad function behind them (ActiveRoute, rooms, xSignals, unions, snippets, harnesses, device
  sheets, variants UI, the Situs autorouter) are left out of the menus, not shown disabled.

<a id="studied"></a>

## 2. What was studied

- Altium Designer 21.7.2, driven live on a 2-layer through-hole board with a small hierarchical schematic.
- Its menu, popup, toolbar and shortcut definitions, which ship as text resource files beside the program. They
  define every command (`PL` entries: command, caption with mnemonic, up to two shortcuts) and every menu tree
  (`Tree` entries, with the `Popup` letter that opens the tree at the cursor). The tables in section 6 come from
  those definitions, checked against the running program. The in-command routing keys are not in those files; they
  were read from the program's own in-command shortcut list (`Shift+F1` while routing).
- A second live session on 2026-11-27, on a larger two-layer board and its schematic, read the in-command key lists
  of the other commands (moving a component, placing lines and dimensions, wiring, placing labels and ports,
  dragging), the width, via and grid pickers, and the heads-up display; then the right-click menus of both editors
  (6.6), polygon pours, buses, sheet symbols, ports, moving a selection, the Route menu, length tuning and
  differential-pair routing. The in-command lists are in 6.7.
- This tree: the tool framework, both editors, the router and the 3D viewer. File and line references below are to
  `8bc6620158` and will drift; search for the symbol.

<a id="altium-interaction"></a>

## 3. How Altium's interaction works (the parts that matter)

**3.1 Popup keys and sequences.** Almost every unmodified letter opens a menu at the cursor. The letter is the
menu's own mnemonic: `F` File, `E` Edit, `V` View, `C` Project, `P` Place, `D` Design, `T` Tools, `U` Route (PCB),
`R` Reports, `W` Window, `H` Help. More letters open menus that are not on the menu bar: `S` Select, `X` DeSelect,
`M` Move, `A` Align, `J` Jump, `Z` Zoom, `O` Options, `Y` Filter, and on the PCB `G` Snap Grid, `N` Netlist
(connection lines) and `I` Component Placement. The next letter picks an item by its underlined mnemonic, and
submenus nest, so commands are typed as sequences: `P` `W`, `P` `T`, `E` `D`, `M` `S`, `S` `A`, `X` `A`, `V` `F`,
`J` `C`, `T` `G` `A`, `U` `U` `A`, `D` `R`. Users type them without looking; the menu is there for when they
hesitate. This is the single most important thing to reproduce.

**3.2 A few direct keys** sit beside the sequences: `PgUp`/`PgDn` zoom about the cursor, `Home` re-centers on the
cursor, `End` redraws, `Ctrl+PgDn` fits everything, `Ctrl+M` measures, `Shift+C` clears the current filter or
highlight, `Shift+F` finds similar objects, `F11` shows the Properties panel, `Ctrl+R` rubber-stamps (duplicate).
On the PCB: `L` opens View Configuration, `Ctrl+D` its View Options tab, `Q` toggles mm and mil, `G` opens the grid
popup, `Ctrl+G` grid properties, `Shift+E` cycles hotspot snapping, `Shift+S` cycles single-layer mode, `Shift+R`
cycles the routing conflict mode, numpad `+` and `-` step through layers, numpad `*` steps through signal layers,
`Ctrl+F` flips the board, `2` and `3` switch 2D and 3D, `[` and `]` change how far masked objects are dimmed. In the
schematic: `G` and `Shift+G` cycle the snap grid, `Space` rotates the selection, `Ctrl+W` places a wire.

**3.3 In-command keys.** While a command runs (placing, wiring, moving, routing) a second, fixed set of keys
applies. Its core is shared by every command:

| Key | Meaning in every command |
|---|---|
| `Space` / `Shift+Space` | rotate counterclockwise / clockwise what is on the cursor; while wiring or routing, `Space` flips the corner direction and `Shift+Space` cycles the corner style |
| `X` / `Y` | flip (schematic) |
| `Tab` | pause the command and edit the properties of what is being placed or routed, before it is placed |
| `Backspace` | remove the last vertex or the last committed segment |
| `Enter` | same as a left click |
| `Esc` or right-click | back out one level: drop the current wire or route but stay in the command; again to leave the command |
| `Shift+F1` or `` ` `` | show the list of keys this command accepts, as a menu at the cursor |
| arrows, `Shift+`arrows | move the cursor one grid step, ten grid steps |
| `PgUp` `PgDn` `Home` `End` | zoom and pan still work mid-command |

Commands are sticky: after placing a part or finishing a wire the command stays active for the next one.

Around that core each command adds keys of its own, listed in 6.7: `Ins` inserts a vertex while wiring and copies
the attributes of the object under the cursor while placing; moving a component on the PCB has `L`, `X`, `Y`, a
pushing mode and alignment held on `Ctrl` and `Shift`; placing a PCB line has nearly the router's set. And the list
itself has two forms, a menu at the cursor or a modal dialog (key, action, Close), and the form is not fixed per
command: moving one component showed the menu and moving a selection the dialog, with the same entries. A menu at the
cursor everywhere (5.5) is the consistent choice.

**3.4 Routing.** One command (`P` `T`, `U` `T` or `Ctrl+W`). Click a pad or track to start, click to commit
corners. The last segment is drawn hatched and is not committed by the click (look-ahead, toggled by `1`). The full
key list read from the program:

| Key | Routing function |
|---|---|
| `Space` | toggle elbow side |
| `Shift+Space` | cycle corner style (45, 45 with arc, 90, 90 with arc, any angle) |
| `Shift+R` | cycle conflict resolution mode (the user works in HugNPush; others are Ignore, Push, Walkaround, Stop at first obstacle) |
| `Backspace` | undo the last commit |
| `Enter` | commit |
| `Ctrl+Click` | autocomplete the segments to the target |
| `1` | look-ahead mode |
| `Shift+D` | toggle loop removal |
| `Shift+F` | toggle follow mode |
| `Ctrl+W` | show clearance boundaries |
| `Shift+W` / `Shift+V` | choose a favorite width / via size from a list at the cursor |
| `3` / `4` | cycle the source of the track width / via size (user choice, rule minimum, rule preferred, rule maximum) |
| numpad `+` `*` / numpad `-` | next / previous layer, inserting a via |
| `Ctrl+L` | select layer from a list |
| `L` | switch the layer of the trace being drawn |
| `2` | add a via without changing layer |
| `/` | add a fanout via and suspend |
| `6` / `8` | change / select the routing transition (via type) |
| `7` / `9` | next routing target / swap to the opposite route point |
| `Shift+A`, `Shift+G`, `Shift+Ctrl+G`, `Shift+C`, `Shift+T` | accordions, length gauge, glossing effort, subnet swapping |
| `Tab` | pause; the Properties panel shows net, layer, via size, width, conflict mode and corner style, each with its key beside it |

While routing, the heads-up display and the status bar read, for example:
`Track 45:HugNPush Obstacles [Width From: Rule Preferred] [Via-Size From: Rule Preferred][Thru 1:2] Gloss: Strong`,
then net length and segment size. Objects not on the routed net are dimmed, and the layer tabs for non-signal layers
gray out.

**3.5 Views.** The View Configuration panel (`L`) has two tabs. Layers & Colors: a tree of layer groups (signal and
plane, component layer pairs, mechanical, other), an eye and a color swatch per layer, saved layer sets, the active
layer. View Options: 3D on or off, single-layer mode, and an Object Visibility table with a transparency slider per
kind of object (pads, vias, arcs, tracks, polygons, regions, fills, texts, rooms, dimensions, keepouts, 3D bodies),
with an Advanced matrix of layer by object kind. The user's working "transparent 2D" setting, the same on both
copper layers, is:

| Object | Transparency | KiCad opacity |
|---|---|---|
| Pads | 20 % | 0.80 |
| Vias | 0 % | 1.00 |
| Tracks, arcs | 15 % | 0.85 |
| Polygons (pours) | 70 % | 0.30 |
| Regions, fills | 40 % | 0.60 |
| Text, dimensions, keepouts | 0 % | 1.00 |

Along the bottom of the PCB window is a row of layer tabs, one per visible layer, each with its color; a click makes
a layer active, and a swatch at the left end (`LS`) shows the active layer's color and opens the layer sets.
`Shift+S` cycles normal view, other layers grayed, other layers hidden (the two modes the owner has enabled);
multi-layer pads stay visible. A heads-up
display at the top-left of the canvas shows cursor position, delta from the last click, the active layer, the snap
settings and the net and component under the cursor (`Shift+H` hides it, `Insert` zeroes the delta).

**3.6 3D.** `3` redraws the same document in 3D at the same position and zoom, `2` goes back. `0` looks straight
down, `9` rotates 90 degrees, `8` is isometric, `Ctrl+F` flips the board, `Shift`+right-drag orbits, right-drag
pans. Footprints carry 3D bodies: extruded shapes or embedded STEP models, with standoff height and rotation.

**3.7 Window furniture.** Document tabs across the top. Panels dock and auto-hide: Projects on the left,
Properties (and Components) on the right. With nothing selected, Properties shows document options: the selection
filter as a set of toggle buttons, units, grids, snap options. A small "Active Bar" of the most used placement
commands sits at the top center of the canvas. `Tab` and a double-click both land in the Properties panel (the
owner has "double click runs the inspector" on in both editors). `Ctrl`+`Tab` and `Ctrl`+`Shift`+`Tab` step the document
(and footprint) tabs; `Ctrl`+`` ` `` opens the layer-preset switcher, and further `` ` `` presses while `Ctrl` is held cycle
it (on macOS the physical Control key, since `Cmd`+`` ` `` is the system's window cycling). Plain `` ` `` (Highlight Net) and
`Alt`+`` ` `` (Toggle Net Highlight) are unchanged; `Ctrl`+`Tab` keeps cycling the presets while the Appearance panel has
the focus.

**3.8 Rules from Altium's documentation that the tables do not show.** Altium's online documentation is no longer
versioned, so these describe the current product; where the installed 21.7 resource files disagree, the files win.

- *Keys depend on state.* The same key has a meaning idle, another while routing and another while moving a
  component: `1`/`2`/`3` are view modes idle and look-ahead, via, width source while routing; `Shift+R` is the
  conflict mode while routing and component re-route while moving; `Shift+D` is the heads-up delta idle and loop
  removal while routing; `Shift+G` heads-up tracking and length gauge; `Shift+F` Find Similar and follow mode;
  `Shift+C` clear filter and subnet swap; `Ctrl+W` start routing and clearance boundaries; `Shift+V` violations
  popup and via size. Section 5.5's context aliases exist for this.
- *Placing a part.* `P` `P` opens the component chooser; a click places the part and another of the same part is on
  the cursor at once; right-click or `Esc` leaves. The part is held by its nearest pin end. A designator typed
  through `Tab` on the first part (`R1`) seeds the next ones (`R2`, `R3`). Dropping a part onto a wire cuts the
  wire onto its pins.
- *Wiring.* The segment on the cursor is a look-ahead; a click commits the one before it. `Shift+Space` cycles 90,
  45, any angle and an automatic point-to-point mode. `Insert` adds a vertex. Within the snap distance of a pin
  end or wire end the cursor leaves the grid, jumps to it and shows a marker. Junctions are made automatically.
- *Move and drag.* Move ignores connections, drag keeps them; a mouse drag is whichever "Always Drag" says and
  `Ctrl` gives the other. With "Drag Orthogonal" attached wires stay at 90 degrees and gain corners. During a drag
  `Space` rotates and `Ctrl+Space` flips the corner of the attached wires (this is what the installed key table
  says; one documentation page has them the other way round). `Ctrl`+arrows nudge the selection one grid step,
  `Shift+Ctrl`+arrows ten.
- *Text.* With in-place editing on: click a text, pause, click again, or select it and press `F2`; `Enter` or a
  click elsewhere commits. Two quick clicks are a double-click and open Properties.
- *Labels and ports.* A net label's hot spot is its lower-left corner and must touch a wire or pin end. A trailing
  number increments on every placement. A port takes two clicks: one end, then the length.
- *Selection.* A click replaces the selection, `Shift`+click toggles one object, a click on empty space clears.
  On the PCB `Tab` widens the selection: segment, connected tracks on the layer, all connected copper, the net.
  `Ctrl`+click on a net object highlights the net and dims the rest, `Shift+Ctrl`+click adds another net,
  `Ctrl`+click on empty space clears.
- *Routing.* Clicking the target pad ends that connection and the command stays active. Starting on an existing
  track picks up its width. `,` and `.` change the arc radius in the arc corner styles. Dragging a routed segment
  slides it and its neighbors keep their angles; `Ctrl`+drag moves it alone. Routing a new path that rejoins the
  old one removes the old loop.
- *Moving a component.* `Space` and `Shift+Space` rotate by the rotation step (90 degrees), `L` flips to the other
  side, `Tab` edits it, `Ctrl`+arrows nudge.
- *Polygons.* Right-click or `Esc` closes the outline and finishes; after a reshape the old copper stays drawn
  until repour.
- *3D.* Holding `Shift` shows an orbit sphere at the cursor, which sets the pivot; `Shift`+right-drag then rotates.

<a id="kicad-foundations"></a>

## 4. What KiCad gives us to build on

**4.1 Actions and hotkeys.** Every command is a `TOOL_ACTION` (`include/tool/tool_action.h`) with a dotted name, a
scope (`AS_CONTEXT`, `AS_ACTIVE`, `AS_GLOBAL`), a default hotkey and one alternate. Hotkeys resolve in
`ACTION_MANAGER::UpdateHotKeys` / `processHotKey` (`common/tool/action_manager.cpp`; the layering itself is
`ACTION_MANAGER::ResolveHotKey`): compiled default, then legacy
file, then the user's `user.hotkeys` (a tab-separated file: name, key, alternate key; read and written in
`common/hotkeys_basic.cpp`). There is one user set and no notion of a named scheme.

**4.2 Dispatch.** Canvas key events go to `TOOL_DISPATCHER::DispatchWxEvent`, then
`TOOL_MANAGER::processEvent` → `DispatchHotKey` → `ACTION_MANAGER::RunHotKey`. `RunHotKey` looks the key up in
`m_actionHotKeys` (one keycode to a list of actions) and prefers an `AS_CONTEXT` action belonging to the
highest-priority tool on the active stack; failing that a global action. Only keys no hotkey claims reach a tool's
event loop. Two consequences: the same key can mean different things inside different tools (the conflict checker
in `HOTKEY_STORE::CheckKeyConflicts` already allows it), and there is no multi-key sequence support anywhere.

**4.3 Menus.** Each frame builds its menu bar in code (`sch/menubar.cpp`, `pcb/menubar_pcb_editor.cpp`) from
`ACTION_MENU`s. `TOOL_ACTION::GetMenuItem()` escapes `&`, so action items have no mnemonics; a mnemonic needs the
override label of `ACTION_MENU::Add`. `WX_MENUBAR` installs an empty accelerator table, so on Windows the menu bar
does not steal keys. A popup can be shown from any handler with `PopupMenu` on an `ACTION_MENU`
(`ACTION_TOOLBAR::showContextMenu` does it); selection goes back through `ACTION_MENU::OnMenuEvent` to the tool
manager. Tool context menus go through `TOOL_MANAGER::DispatchContextMenu`. KiCad's own popups use mnemonics on
Windows and GTK and leave them out on macOS, where native menus have none.

**4.4 Toolbars and panels.** Toolbars are declared per frame in `*_TOOLBAR_SETTINGS::DefaultToolbarConfig`
(`TOOLBAR_CONFIGURATION`), customizable by the user. Panels are wxAUI panes; layout is saved per frame. There are
no named layouts.

**4.5 Mouse.** `COMMON_SETTINGS::m_Input` already has what Altium's mouse needs: right-drag pans by default and a
right-click without a drag still opens the context menu; the wheel's zoom and pan modifiers are settings
(`scroll_modifier_zoom`, `scroll_modifier_pan_h`, `scroll_modifier_pan_v`); middle-drag can zoom. Implemented in
`WX_VIEW_CONTROLS`.

**4.6 Settings and build options.** New global preferences go in `COMMON_SETTINGS` (`kicad_common.json`). The fork's
house options are declared in the top `CMakeLists.txt` (`_KICAD_HOUSE_DEFAULT`, ON when `KICAD_VERSION_EXTRA` is
`reckless`) and only choose defaults: `KICAD_HOUSE_THEME` picks the starting color theme by `#ifdef` in
`color_settings.cpp`. Follow that pattern.

**4.7 Schematic editor.** Already close: `X`/`Y` mirror, `Shift+Space` cycles the wire mode (`lineModeNext`),
`Backspace` removes the last segment, a plain mouse drag keeps wires attached (`input.drag_is_move` false), box
selection direction means the same, `E` opens properties of a part still on the cursor, right-drag pans. Different:
`Space` resets local coordinates, rotate is `R`, wire posture is `/`, `Tab` steps through net items, `PgUp`/`PgDn`
change sheet, zoom is `F1`/`F2`. Missing: in-place text editing, auto-increment of labels inside the label tool,
any way to end a command with a right-click.

**4.8 PCB editor and router.** The router (`pcb/router/router_tool.cpp`) has the functions but other keys:
posture `/`, corner mode cycle `Ctrl+/`, `CycleRouterMode` (Highlight collisions, Shove, Walk around; no default
key), widths `W`/`Shift+W`, via sizes `'`/`\`, custom size dialog `Q`, undo segment `Backspace`, attempt finish `F`,
route from other end `Ctrl+E`, via `V`, select layer and place via `<`. A layer-change key pressed mid-route
(`+`, `-`, `PgUp`, `PgDn`) arms a through via to that layer automatically (`ROUTER_TOOL::handleLayerSwitch`), which
is Altium's behavior. `fix_all_segments` (default true) is the inverse of Altium's look-ahead. Views: the Appearance
panel has opacity sliders for tracks, vias, pads, zones, filled shapes and images (stored per project in
`.kicad_prl` as `board.opacity.*`), layer presets, viewports, and an inactive-layer mode Normal, Dim, Hide cycled by
`H`, which is single-layer mode under another name. Layers composite with alpha, the active layer on top. Missing:
layer tabs, a heads-up display, a mask-level key, a grid popup, `Ctrl+Shift`+wheel layer change, any single-key
access to the Appearance panel.

**4.9 3D.** The viewer is a separate top-level frame (`EDA_3D_VIEWER_FRAME`, opened by `ACTIONS::show3DViewer`,
`Alt+3`), destroyed on close, so its camera is lost. Nothing raises the PCB editor from it. `EDA_3D_CANVAS` can be
embedded (footprint chooser, 3D model preview). Footprints carry `FP_3DMODEL`s (STEP, VRML and others, embeddable
with `kicad-embed://`), and upstream now has a first-class extruded body, `PCB_3D_BODY` (height, standoff, outline
source, material), edited in the 3D Models tab of the footprint properties. The Altium importer embeds STEP models,
and since #206 makes each Altium extruded body a `PCB_3D_BODY` with an outline of its own (RECKLESS.md, 3D bodies).

<a id="architecture"></a>

## 5. Architecture

Six pieces. The first three carry most of the muscle memory and should land first.

<a id="no-profile-switch-history"></a>

### 5.1 There is no profile switch (#208)

The design had one global setting, `input.interaction_profile` in `COMMON_SETTINGS`, with two values (`kicad` and
`altium`), a selector at the top of Preferences > Hotkeys, a `KICAD_HOUSE_INTERACTION` build option that chose the
default, and a `CommonSettingsChanged( ... | INTERACTION_PROFILE_CHANGED )` path that rebuilt every open frame. All of
that is gone (step 1 of #208). What remains:

- The helper functions that decided between the two profiles are gone; the callers hold the Altium-style answer.
- Settings that had a value of -1 meaning "follow the profile" (`input.right_click_cancels`, `input.in_place_editing`,
  `pcb_display.live_3d_refresh_mode`, `board.auto_track_width_mode`,
  `project_defaults.board_opacity.profile_look`) default to 1, the Altium-style value. A file that stores 0 or 1 keeps
  it, and a stored -1 reads as on.
- The Altium mouse preset (section 5.6) is the default of a new configuration: the input settings' defaults are the
  preset's values, so a fresh configuration is marked as having had it, with no info bar. An existing configuration
  whose `input.is_mouse_preset_applied` is false gets the preset once at startup, with its info bar, and the flag
  is then set (it was `input.altium_mouse_preset_applied` until #899, and a file holding that key is migrated on
  load). The PCB editor's `Ctrl`+click highlight is part of it and follows the same rule.
- One user hotkey file, `user.kictium.hotkeys`, holds the user's overrides over the table. Until #899 it was
  `user.altium.hotkeys`: that file is read while there is none under the present name, and the next save writes the
  present one, leaving the earlier file in place. A `user.hotkeys` left by the retired KiCad profile is not read and not
  deleted.

Where the code is:

```
include/hotkey_defaults.h, common/hotkey_defaults.cpp   the layer of hotkey resolution built from the default table
include/view_presets.h, common/view_presets.cpp         the two 2D view presets, the first-run theme, the dimming step
include/slow_click.h                                    the slow second click that edits schematic text in place
include/camera_drag_mode.h                              what a drag does to the 3D viewer's camera
common/interaction/default.hotkeys                      the checked-in default table, embedded at build time
common/interaction/key_sequence.{h,cpp}                 the sequence state machine (no wx, unit-testable)
common/interaction/menu_def.{h,cpp}                     declarative menu trees and their builders
sch/interaction/sch_menus.cpp                      the schematic trees
pcb/interaction/pcb_menus.cpp                        the PCB trees
```

The static `common` library is linked into every module, so the layer is rebuilt from the embedded table where it is
needed and never kept in a static.

The owner chose the name "Altium-style" (section 9). This note says "the profile" for the Altium-style behavior as a whole.

<a id="hotkey-layers-history"></a>

### 5.2 A profile layer in hotkey resolution

`processHotKey` gains a layer: compiled default → legacy file → profile table → user file. The profile table is a checked-in
tab-separated file in the `user.hotkeys` format, one per profile, embedded at build time the way
`reckless_color_theme.json` is, so the hotkey importer's parser reads it. An action the table does not name keeps
its compiled default unless that key is taken by the profile, in which case it is unbound. That rule matters:
the profile takes nearly every bare letter for sequences, so KiCad's single-letter defaults (`A`, `W`, `M`, `E`,
`X`, `V` and the rest) must drop out rather than fight.
A key is taken in the scope of the action that binds it (step 3, #136): a `common.` action takes it in every editor,
and an `eeschema.` or `pcbnew.` action in that editor only, so the two editors' tables can give one key different
meanings. An `AS_CONTEXT` action keeps its stock key where a root takes the letter, because inside its command it wins
(5.3).

The user's own changes are stored per profile: `user.hotkeys` for `kicad`, `user.<profile>.hotkeys` otherwise, so
switching profiles never destroys a customization. For a profile other than `kicad` the editor writes only the actions whose keys differ from
the profile's resolved defaults (compiled, legacy, table), an action the user unbound as an explicit empty binding and
an action set back to its default not at all, so a later change to the profile's table reaches everything the user never
changed; `kicad` keeps upstream's whole-set write. The legacy file is read for the schematic and PCB editors' actions only. In the hotkey editor "Reset to defaults" means the profile's
defaults (`HOTKEY_STORE::ResetAllHotkeysToDefault`), and conflict checks run on the resolved set.

<a id="key-sequences-history"></a>

### 5.3 The key-sequence engine

A sequence is a path through a menu tree. The engine is a small state machine owned by the tool manager:

- **Roots.** Each popup letter is a real `TOOL_ACTION` (`common.Sequence.place`, `common.Sequence.edit`, and so on,
  `AS_GLOBAL`) whose profile hotkey is the letter. That keeps the hotkey editor, the conflict checker, labels and
  user remapping working with no special cases, and it lets an `AS_CONTEXT` action of an active tool claim the same
  letter inside a command, which is exactly Altium's rule that in-command keys win.
- **Pending state.** Running a root action enters the pending state at that tree's node. The next key press is
  looked up among the node's children by mnemonic, before normal hotkey dispatch (hook: top of
  `TOOL_MANAGER::DispatchHotKey`). A leaf runs its action and clears the state. A submenu becomes the new node. `Esc`
  clears the state. Any other key clears the state and is then dispatched normally, so a mistyped sequence costs
  nothing. Modifier-only events are ignored.
- **The menu is a hint, not the mechanism.** On entering the pending state, start a short timer (default 300 ms,
  the owner's choice; a preference, 0 to show at once). If the sequence completes first, nothing is drawn: a fluent user never sees a
  menu flash. If the timer fires, show the node's menu at the cursor as a native popup built from the same tree.
  From then on the native menu handles the next letter through its mnemonics (Windows, GTK), and mouse and arrow
  keys work. Because the engine has already consumed the keys typed so far, type-ahead cannot be lost while the
  menu is being mapped, which is the failure a pure native-popup design has on GTK.
- **macOS.** A native popup cannot be the hint there: Cocoa runs the menu in a modal loop, so the engine gets no
  keys, `performKeyEquivalent` fires the first bare-letter match anywhere in the menu tree (submenus included, so `P`,
  wait, `T` ran Place > Board Graphics > Table and not Track), and where nothing matches type-select eats the key
  (found on a Mac screen, issue #144). So on macOS the hint is a popup window the program draws
  (`KEY_SEQUENCE_POPUP`, `common/dialogs/`), which never takes keyboard focus: keys keep reaching the frame's own key
  path, the engine stays pending and reads them exactly as on the fast path, and the window is only a picture of the
  engine's node. It redraws in place when the engine descends into a submenu, hides when the sequence ends or the
  frame is deactivated, and a click on an enabled row is the same as typing its letter. Its rows
  (`BuildKeySequenceRows`, `include/key_sequence_rows.h`) come from the same tree, with `.When()` honored (a disabled
  row is drawn dimmed), key-only entries skipped and the action's own hotkey in the right-hand column; the highlighted
  row differs by luminance, not hue. Windows and GTK keep the native menu, whose mnemonics work. The environment
  variable `KICAD_KEY_SEQUENCE_POPUP=1` forces the window on any platform (`0` forces the native menu), for tests and
  for trying it on Linux.
- **Inside a command.** Sequences still work mid-command for view commands, as they do in Altium (`V` `F` while
  routing). The engine does not cancel the active tool; whether the leaf action interrupts it is the action's own
  business, as today.
- **Status.** While pending, show the keys so far in the status bar's tool field (`P ›`), so a half-typed sequence
  is visible.

`key_sequence.cpp` holds no wx types: it takes key codes and a tree, and returns "consumed", "run this action",
"show this node" or "not mine". It is tested in `qa_common` without a GUI.

<a id="menus-as-data-history"></a>

### 5.4 Menus as data

The menu bar and the sequence engine must read the same tree, or they drift. Define a small declarative form:

```cpp
struct MENU_DEF
{
    const char*              label;     // with '&' mnemonic, translatable
    const TOOL_ACTION*       action;    // leaf, or nullptr
    std::vector<MENU_DEF>    children;  // submenu
    SELECTION_CONDITION      show;      // optional
    bool                     separator;
};
```

and two consumers: `BuildActionMenu( const MENU_DEF&, TOOL_INTERACTIVE* )` for the menu bar and popups, and the
sequence engine. Each frame's `doReCreateMenuBar()` starts with: if the profile is active, build from this frame's
tree and return. Label text is the profile's own (so `&` mnemonics are under our control and unique within a menu;
a QA test checks uniqueness and that every action exists), and the hotkey shown beside an item comes from the
action as usual. The sequence is shown too where there is room, the way Altium underlines letters.

The trees for both editors are in section 6. They follow Altium's grouping, keep only items KiCad can do, and add
KiCad-only commands where an Altium user would look for them (for example Net Inspector under Design, Symbol
Fields Table under Tools). KiCad's own Preferences menu becomes `T` `P` (Tools > Preferences) and `O`; Inspect's
items move to Tools and Reports.

**Right-click menus are rebuilt too** (the owner's choice, section 9), from `MENU_DEF` trees like the menu bar.
Today the selection tool owns the idle context menu (`SCH_SELECTION_TOOL::Init`, `PCB_SELECTION_TOOL::Init`) and
other tools append their items to it in their own `Init` (edit, move, align, inspection, wire, router), each with a
`SELECTION_CONDITION`. Leave all of that in place for the `kicad` profile. For this profile build a second
`CONDITIONAL_MENU` per editor from one tree, each node's `show` condition becoming the item's condition, and have
the selection tool show that one instead (choose at the point it calls `ShowContextMenu`, so switching profile
needs no tool re-initialization). The trees are in section 6.6. Three rules:

- Altium's order, which never moves: Find Similar and Clear Filter first; then the Place submenu (the same tree as
  `P`); then the "Actions" submenus, most of them shown whatever is under the cursor, with entries that do not apply
  disabled rather than removed; then Align, Cross Probe, the clipboard, and Properties last. The PCB has a shorter
  form over free space (6.6).
- Nothing is lost. Every action KiCad offers on right-click today must be reachable in the rebuilt menu, KiCad-only
  ones inside the Actions submenu of their object (for example Drag 45 and Break Track under Track Actions, Pin
  Tricks under Pin Actions). A test compares the two menus' action sets against a short list of deliberate drops.
- Menus shown inside a command are not these: a right-click in a command backs out (5.5), and `Shift+F1` shows the
  running tool's own menu, which stays as KiCad builds it.

<a id="in-command-keys-history"></a>

### 5.5 In-command keys and command conventions

Most in-command keys are plain rebinding, because `RunHotKey` already prefers the active tool's context actions.
Three additions make the rest possible.

**Context aliases.** Some keys must mean one thing idle and another inside a command (`L` opens the Appearance
panel idle and flips a footprint to the other side during a move; `Space`, `Tab`, digits likewise), but the
existing action is global. Add thin `AS_CONTEXT` alias actions owned by the tool whose loop is running
(`pcb.InteractiveMove.flipWhileMoving`, `sch.InteractiveMove.rotateWhileMoving`, and so on) that forward to
the real handler. They have no default key in the `kicad` profile, so stock behavior is untouched.

**Right-click ends the command.** New setting `input.right_click_cancels` (on in the profile). When a tool other
than the selection tool is running, a right-click without a drag is delivered as `cancelInteractive` instead of
opening the context menu (hook: `TOOL_DISPATCHER::handleMouseButton`, where `TA_MOUSE_CLICK` for `BUT_RIGHT` is
made). Each drawing loop already treats cancel as "drop the current item, stay in the tool, second cancel leaves",
which is Altium's two-level exit. One difference to fix in the wire tool: Altium's right-click keeps the vertices
already clicked and discards only the segment on the cursor; make cancel-from-right-click finish the wire at the
last clicked vertex. The context menu stays reachable mid-command through the next item.

**The in-command key list.** `Shift+F1` and `` ` `` run a new global action that shows the active tool's context
menu at the cursor (`CMENU_NOW`). KiCad's tool context menus already list the tool's actions with their keys, so
this is Altium's in-command shortcut list for free. Note the caveat in `DispatchContextMenu`: the loop stops at the
first tool whose trigger is `CMENU_BUTTON`, so set the trigger on the tool that is actually active.

**Tab.** Bind `Tab` to the properties action (or its context alias) in every placement and move loop: part on the
cursor, label on the cursor, text. In the router bind it to `CustomTrackViaSize`. KiCad opens a modal dialog where
Altium pauses and uses a panel; that is acceptable. `nextNetItem` and `skip`, which hold `Tab` today, move.

<a id="mouse-history"></a>

### 5.6 Mouse

Selecting the profile for the first time applies a mouse preset and says so; everything stays editable in
Preferences > Mouse and Touchpad:

- wheel scrolls vertically, `Shift`+wheel horizontally, `Ctrl`+wheel zooms (KiCad's "trackpad defaults" mapping);
- right-drag pans (already the default), middle-drag zooms;
- `Ctrl+Shift`+wheel changes the active layer on the PCB (new: a wheel hook in the PCB frame that runs
  `layerNext`/`layerPrev`; mid-route those already insert the via);
- `Ctrl`+click on a PCB net object highlights the net: turn on the existing `editing.ctrl_click_highlight`, and
  check that `Shift+Ctrl`+click adds a net and `Ctrl`+click on empty space clears, adding them if not;
- `Ctrl`+click while routing runs `routerAttemptFinish` (new mouse binding in `ROUTER_TOOL::performRouting`).

The wheel mapping is the owner's own Altium setting (wheel scrolls, `Ctrl` is required to zoom), read from that
installation, not just Altium's default.

**As built (step 4).** The aliases are `sch.InteractiveMove.*WhileMoving` and `sch.InteractiveDrawing.*WhilePlacing`
(rotate counterclockwise and clockwise, mirror horizontally and vertically, properties) and `pcb.InteractiveEdit.*WhileMoving` and
`pcb.InteractiveDrawing.*WhilePlacing` (rotate both ways, flip, properties). An alias is a `TOOL_ACTION_ARGS::ForwardTo()`
action: `ACTION_MANAGER::RunHotKey` picks the context action of the tool highest on the stack, as it always did for
a key two actions share, and runs the action it forwards to. The sequence roots are global, so a running command's alias wins
their letter and the root runs when no such command does. `input.right_click_cancels` is switched with the profile
(`a setting change`); the cancel it makes carries `TOOL_EVENT::CANCEL_FROM_RIGHT_CLICK` so a loop can tell it from Esc,
and only the wire tool does (it restores the wires as they stood at the last click and drops those on the cursor).
The key list is `common.Control.showToolContextMenu`, which `TOOL_MANAGER::processEvent()` turns into the right-click the tool that is
running reacts to (tools show their own menus on it, from their loops; the `CMENU_NOW` of the first draft of this note opens nothing
for them, whose trigger is off once they have shown their menu, and the dispatcher's right-click cancel does not touch it).
`Tab` left `Next Net Item` (now Edit > Select > Next Net Item, `E S N`; `Shift+Tab` still
goes to the previous one) and `Skip` (its command's right-click menu). The mouse preset is applied once per
settings file (`input.is_mouse_preset_applied`, and `editing.is_mouse_preset_applied` for the PCB editor's Ctrl+click highlight),
when a frame starts or the profile is chosen in Preferences, and announced in the info bar.
`Shift+Ctrl`+click adds the net under the cursor to the highlighted ones when Ctrl+click highlights (`highlightNetAdd`).

**Net color override (#223).** `F5` (`pcb.Control.netColorOverrideToggle`) switches the override on and off for the whole
board. On is KiCad's own `NET_COLOR_MODE::ALL` (the colors of Appearance > Nets, and of the netclass), off is its ratsnest-only
default, so there is no second color store: `ToggledNetColorOverride()` is the switch and the old three-state cycle
(`netColorMode`) keeps no key. Appearance > Nets, right-click: **Change Net Color...** and **Display Override > Selected On /
Selected Off**; Off keeps a net in the layer's color while the override is on (`PCB_RENDER_SETTINGS::GetNetsWithoutColorOverride`,
saved by net name in the project's local settings as `board.nets_without_color_override`). No default override colors were added:
a net has one only when the user gives it one. Ctrl+click highlight and `Shift+C` were already in (above); what was missing is the
heads-up line, "Highlight NET  Length L  Nodes N", shown while exactly one net is highlighted (length: tracks, vias and pad-to-die
of the net as the Net Inspector counts them; nodes: its pads). **Not built:** Board Insight's hover display, the second half of #223.

<a id="pcb-views-history"></a>

### 5.7 PCB views

**Appearance by key.** `L` shows the Appearance panel and puts focus on its Layers tab; `Ctrl+D` on its Objects
tab. If the pane is hidden or collapsed, show it; a second `L` returns focus to the canvas.

**Transparent 2D.** Ship a named view configuration with the opacities in section 3.5 and make it what a new
project starts with under the profile. KiCad's object opacities are global, not per layer; the user's values are
the same on both copper layers, so nothing is lost. Tracks and arcs share one slider in KiCad, as do regions and
fills ("filled shapes"). Zone fills draw solid, at opacity 0.30. `LAYER_PRESET` (`include/project/board_project_settings.h`) saves layer and object visibility, the flip state and
the active layer but not the opacities, which live in the project's local settings; either add them to the preset
or make the profile write them when a project has none, so a new project opens in this look.

**Single-layer mode.** `Shift+S` cycles `HIGH_CONTRAST_MODE` Normal → Dimmed → Hidden → Normal
(`highContrastModeCycle`, today on `H`). Check that through-hole pads and vias stay fully visible in both modes, as
in Altium. `magneticSnapToggle`, which holds `Shift+S`, moves to `Shift+E`, Altium's key for the same idea.

**Mask level.** `[` and `]` step `appearance.hicontrast_dimming_factor` down and up and repaint (new actions). Net
highlight does not use this level: Altium keeps a separate one for it (see "As built (Kictium 2D presets, #178)").

**Layer tab bar.** New widget, `PCB_LAYER_TAB_BAR`, an AUI pane docked under the canvas in the PCB and footprint
editors: at the left a swatch in the active layer's color that opens the layer presets (Altium's `LS`), then one tab
per visible layer in stack order (copper first, then the paired technical layers, then the rest), each a color chip
and the layer name, the active one bold. Click makes a layer active; right-click shows Altium's menu (see
"As built (layer tab menu, #221)" below); it scrolls when it overflows. It listens to the same events the Appearance panel
does (`layerChanged`, visibility and color changes) and holds no state of its own. A View menu item and a setting
show or hide it. This is the most visible "it looks right" piece and is self-contained.

**Heads-up display.** New overlay at the top-left of the canvas (a child window over the GAL canvas, or a view
overlay item; a child window is simpler and does not repaint the scene): cursor X and Y, delta from the last click,
the active layer in its color, grid and snap state, and the net and reference of what is under the cursor. While
routing it adds one line built from the router's state: corner mode, router mode, width and its source, via size,
layer pair, then net length. `Shift+H` toggles it, `Shift+G` toggles following the cursor, `Insert` zeroes the
delta (`resetLocalCoords`, which leaves `Space`). The status bar keeps showing what it shows today.

**Grid.** `G` opens the grid list as a popup at the cursor (the existing grid submenu from
`EDA_DRAW_FRAME`'s context menu); `Ctrl+G` opens grid properties; `Shift+Ctrl+G` grid overrides; `Q` toggles
units. In the schematic `G` and `Shift+G` cycle the grid (`gridNext`/`gridPrev`), as Altium does there.

**Colors.** The profile starts in Altium's classic colors (the owner's choice): on the PCB top red, bottom blue,
overlay yellow, multi-layer gray and the rest on Altium's dark canvas, so the transparent stack blends to the
colors an Altium eye reads; in the schematic a white sheet, blue wires and parts, dark-red labels and power ports.
Add it as a built-in theme beside "Reckless" for every editor, made the way the Reckless theme is (a generator
script and a checked-in JSON). A theme in these layer colors already exists outside this repository with the
converted libraries and is the reference. Any theme stays selectable in Preferences > Colors.

**As built (step 6).** The views are PCB-editor actions in `pcb/tools/pcb_control.cpp`, and the profile table
binds them.

- **`L`, `Ctrl+D`.** `pcb.Control.showAppearanceLayers` and `showAppearanceObjects` show the pane when it is hidden
  (by running `showLayersManager`, so the width and the selection filter beside it come back as they were), select the
  notebook tab and put the keyboard focus on the notebook. With the focus in the panel, the panel's own key handler
  (`APPEARANCE_CONTROLS::onCharHook`) takes the Layers key and gives the focus back to the canvas, because the canvas is
  the only window that feeds the hotkey dispatcher; the Objects key selects the Objects tab. A key typed into a text box
  or a list is left to that control. `L` stays the in-command flip key: the alias is a context action, the new action a
  global one, and `ACTION_MANAGER::RunHotKey` prefers the running tool's. Both editors that have the panel (PCB and
  footprint) get the keys; no pane is "collapsed" in AUI terms, so hidden is the only state handled.
- **`[`, `]`.** `maskLevelDown` and `maskLevelUp` move `appearance.hicontrast_dimming_factor` by a tenth (rounded onto
  the tenths so repeated presses never drift), hold it between 0 and 1, save it and recolor. They also take `[` and `]`
  from the router's spreading-distance keys outside that tool; inside it the context actions still win.
- **Net highlight did not follow the factor.** KiCad fades what a net highlight does not highlight by a fixed half
  (`RENDER_SETTINGS::m_highlightFactor`, which also brightens the highlighted items), and high contrast dims by
  `1 - hicontrast_dimming_factor`. Under the profile the fade now uses the mask level: a separate
  `m_highlightDimFactor` follows the high-contrast factor (`PCB_RENDER_SETTINGS::SetHighContrastDimming`) and the stock
  profile keeps its half.
- **Grid.** `G` was already `common.Control.gridNext` from step 3, and `Shift+G`, `Ctrl+G` and `Q` were bound there.
  In the PCB editors `pcb.Control.showGridMenu` takes `G` (a `pcbnew.` action takes its key in that editor only, so
  `gridNext` loses it there) and pops up `GRID_MENU` at the mouse position; the schematic editor keeps `G` and `Shift+G`
  as the next and previous grid. **Settled in step 8:** in the PCB editors `Shift+G` stayed `gridPrev` until the heads-up display
  took it for "follows the cursor".
- **Single-layer mode.** Not cheap to leave alone, and it was not right: in the dimmed and hidden modes a through-hole pad
  and a through via drew on the inactive copper layers' colors (`isActive` is a lookup of the drawn layer in the
  high-contrast set, which holds one copper layer's pad and via copper), so the part of a through-hole pad on the other
  side faded, and with a non-copper layer active a through via did too. Under the profile
  `PCB_RENDER_SETTINGS::IsThroughHoleKept` exempts PTH pads and through vias, in `GetColor` and in `IsDimExempt` (the
  canvas fade).
- **Colors.** (Replaced by the two Kictium 2D themes of #178, below.) `tools/reckless/altium_classic_color_theme.py`
  wrote `common/settings/altium_classic_color_theme.json`,
  which is built in beside "Reckless" (`COLOR_BUILTIN_ALTIUM_CLASSIC`) for the schematic, PCB and Gerber editors; the 3D
  viewer keeps the board's own colors. The script holds the colors as written, not derived, and moves only two:
  the bottom blue to 4.5:1 on the black canvas (the classic pure blue is 1.4:1) and the back overlay likewise. KiCad draws
  a power port in the symbol outline's color, so the "dark-red power ports" are the parts' blue; the labels are dark red.
  `EDA_DRAW_FRAME::ApplyColorThemeOnce` makes it each editor's theme once (`appearance.is_color_theme_applied`, a
  stored flag like the mouse preset's), from the frame constructors and on the retired profile-changed notification.
- **Transparent 2D.** Of the two routes (a preset, or the profile supplying the defaults) the second is built:
  `LAYER_PRESET` would have grown opacities it does not hold and a preset would have to be applied and re-applied, where
  KiCad already seeds a project's local settings from `project_defaults.board_opacity.*` whenever it holds none. Under the
  profile `COMMON_SETTINGS::GetNewProjectOpacities` supplied pads 0.80, vias 1.00, tracks and arcs 0.85, zones 0.30 and
  filled shapes 0.60 there, controlled by the int `project_defaults.board_opacity.profile_look` (-1 follows the profile, 0
  off, 1 on). A project that stores its opacities keeps them. Editing the opacities in the PCB editor's project defaults
  preferences stores the user's values and turns the look off.

**As built (Kictium 2D presets, #178).** Altium's own default 2D colors and its stock Standard 2D and Transparent 2D
view configurations replace the estimated "Altium classic" colors. The values were measured from Altium Designer 21.7.2
and its stock view configurations (2026-11-28).

- **Two built-in themes** replace "Altium classic": "Kictium Standard 2D" and "Kictium Transparent 2D"
  (`COLOR_BUILTIN_KICTIUM_STANDARD_2D`, `COLOR_BUILTIN_KICTIUM_TRANSPARENT_2D`). `tools/reckless/kictium_2d_color_themes.py`
  writes `common/settings/kictium_standard_2d_color_theme.json` and `kictium_transparent_2d_color_theme.json`
  (`--json-dir common/settings`), and the ctest `kictium_2d_color_themes_are_current` fails when either file is stale.
  The two differ only where a color carries Altium's own transparency: the Transparent theme draws the silkscreen at
  alpha 0.85 (Altium's overlay transparency) and the board outline at 0.80 (its keep-out transparency). The schematic
  and Gerber colors are those of the retired theme, unchanged.
- **Migration.** A stored theme key `_builtin_altium_classic` is read as Kictium Transparent 2D: `APP_SETTINGS_BASE::Load`
  rewrites it, and `SETTINGS_MANAGER::GetColorSettings` maps it for any other place that names a theme (the print and
  symbol editor themes).
- **A preset is a theme plus opacities.** `ApplyViewPreset` makes a preset's theme the editor's and
  returns its opacities, which `PCB_DISPLAY_OPTIONS::SetOpacities` sets on tracks and arcs, vias, pads, zones and filled
  shapes in one step (`APPEARANCE_CONTROLS::ApplyViewPreset`). Standard 2D is all 1.00. Transparent 2D is tracks and arcs
  0.85, vias 0.80, pads 0.80, zones 0.25 and shapes 0.60. The Appearance panel has a "View" selector beneath its layer
  presets, which shows the preset whose theme the editor is in and none when it is in another theme. The Altium-style
  View menu has a "2D View Presets" submenu with the same two (`pcb.Control.viewPresetStandard2D` and
  `viewPresetTransparent2D`, unbound).
- **New projects and the first run.** `COMMON_SETTINGS::TransparentTwoDOpacities()` is Transparent 2D's, so a new project
  under the profile opens with zones at 0.25 (was 0.30) and vias at 0.80 (was 1.00); stock keeps KiCad's. The apply-once path
  (`ApplyColorThemeOnce`) now starts the profile in Kictium Transparent 2D.
- **Net highlight.** Altium keeps 60 % of the brightness of everything outside the highlighted net (its "Highlighted
  Objects" level, `HighlightObjectsBlEnd` = 60). That level is separate from the single-layer mask level, so the two are no
  longer coupled: under the profile `m_highlightDimFactor` is 0.60 whatever `[` and `]` do, and stock keeps 0.5. (Step 6
  had them follow one level, as the note above said they should, before this was measured.)

The mapping of Altium's layers onto KiCad's, with the color of each. Cases with no counterpart, or two KiCad layers on one
Altium layer, are marked.

| Altium layer or object | Color | KiCad layer or color key | Note |
|---|---|---|---|
| Top layer | #FF0000 | `F.Cu` | |
| Bottom layer | #0000FF | `B.Cu` | |
| Mid layers 1 to 8 | #BC8E00, #70DBFA, #00CC66, #9966FF, #00FFFF, #800080, #FF00FF, #808000 | `In1.Cu` to `In8.Cu` | KiCad has up to 30: `In9.Cu` onward repeat the eight in order (`In9` is Mid 1) |
| Internal plane 1, 2 | #008000, #800000 | none | KiCad has no plane layers: a plane is a zone on a copper layer, in that layer's color. Recorded only |
| Top overlay | #FFFF00 | `F.Silkscreen` | alpha 0.85 in Transparent |
| Bottom overlay | #808000 | `B.Silkscreen` | alpha 0.85 in Transparent |
| Top paste | #808080 | `F.Paste` | |
| Bottom paste | #800000 | `B.Paste` | |
| Top solder | #800080 | `F.Mask` | drawn at alpha 0.5 in both: a KiCad mask layer is the openings, drawn over the copper, which an opaque color would hide |
| Bottom solder | #FF00FF | `B.Mask` | as above |
| Mechanical 1 | #FF00FF | `Dwgs.User` | |
| Mechanical 2 | #800080 | `Cmts.User`, and `Margin` | two KiCad layers on one Altium layer |
| Drill drawing | #FF002A | `Eco1.User` | no counterpart: the nearest free user layer |
| Drill guide | #800000 | `Eco2.User` | as above |
| Keep-out | #FF00FF | `Edge.Cuts` | Altium draws a board outline on the keep-out layer; alpha 0.80 in Transparent |
| Multi-layer | #C0C0C0 | `board.multi_layer` (`LAYER_VIA_THROUGH`), and `LAYER_VIA_HOLEWALLS` | the color of a through-hole pad and of a through via, on every copper layer they reach (#199, below); the silver is also the via barrel |
| Pad holes | #009190 | `LAYER_NON_PLATEDHOLES` and `LAYER_PAD_PLATEDHOLES` | a plated pad's hole is drawn in it under a theme that names Multi-Layer (#199), and in the board color otherwise; the themes use #004848, Altium's darkened (see #199 below) |
| Via holes | #816200 | `LAYER_VIA_HOLES` | the themes use #1D1600 (#403100 under #199, darkened again for #471), Altium's darkened |
| Connection lines | #9EA175 | `LAYER_RATSNEST` | |
| Selection and highlight | #FFFFFF | `LAYER_DRC_HIGHLIGHTED` and `LAYER_AUX_ITEMS` | KiCad draws a selected item by brightening its own color, and has no key for that |
| DRC error | #00FF00 | `LAYER_DRC_ERROR` | alpha 0.8, as KiCad's markers are drawn |
| DRC waived | #B0E020 | `LAYER_DRC_EXCLUSION` | alpha 0.8 |
| Board area | #000000 | `LAYER_PCB_BACKGROUND` | |
| Grid, coarse | #918D90 | `LAYER_GRID` | |
| Grid, fine | #4D4D5C | `LAYER_SUBGRIDS` | |
| Origin and snap markers | #FFFFFF | `LAYER_GRID_AXES`, the footprint anchor, `LAYER_POINTS` | the cursor is white too |
| (none) | | `F.Fab`, `B.Fab`, `F.CrtYd`, `B.CrtYd`, `F.Adhesive`, `B.Adhesive`, `User.1` to `User.45`, the DRC warning, the constraint and locked-item shadows | no Altium counterpart: carried over from the retired theme |

Approximations. KiCad's opacities are global per kind of object, not per layer, so a few of Altium's stock numbers
cannot be had: Altium's mid-layer pads are opaque (1.00) where its outer-layer pads are 0.80, and KiCad has one pad
slider; Altium's overlays have their own 0.85 for every object where KiCad's silkscreen has only the theme color's alpha,
which multiplies with the object sliders (a silkscreen track is a track, so it takes the track slider as well); the
multi-layer pad and via opacities (both 0.80) are the pad and via sliders, which also set the outer-layer pads and vias;
and keep-out's 0.80 on every object is only the outline's color alpha. Altium's polygon (0.25) is KiCad's zone slider and
its region and fill (0.60) are the filled-shapes slider. Altium's pure blue is 1.4:1 against the black canvas, which the
retired theme lifted; these themes use it as Altium draws it, and the full contrast table is `--table` on the generator.

**As built (through-hole pads and vias, #199).** The two Kictium 2D themes name a Multi-Layer color
(`board.multi_layer`, Altium's #C0C0C0, keyed to `LAYER_VIA_THROUGH`, which no drawing used). A theme that does not name it
(KiCad Default, Classic, Reckless, a user's own) leaves its default, a color with alpha 0, and
`PCB_RENDER_SETTINGS::HasMultiLayerColor()` is false: stock drawing is untouched. When it is true:

- **A through-hole pad** (attribute PTH, any padstack mode) and **a through via** are drawn in that color on each copper
  layer they reach (`PCB_RENDER_SETTINGS::GetColor`), at the pad and via opacities. Net colors do not recolor them.
- **The hole** of a plated pad is drawn in `board.pad_plated_hole` instead of the board color, and a via's hole in
  `board.via_hole`, which the painter always drew. A via was already a ring round its hole (the copper is drawn as an
  annulus of the annular width), so under the preset it is a #C0C0C0 annulus round a hole.
- **Hole colors are darker than Altium's, for luminance** (told apart by luminance, not hue). Altium's pad holes are
  #009190 and its via holes #816200; the themes use #004848 and #1D1600, the same hues at lower value, and the rings
  stay Altium's #C0C0C0. The pad hole was halved for #199 (it had been #009190, 1.78 against the ring). The via hole
  was first #403100 (#199: via ring against hole 4.43 as drawn over a pour, but only 1.15 against the pad hole), and
  #471 darkened it to #1D1600 so the two holes differ by luminance: the via hole is the darker. WCAG 2 ratios as drawn,
  the hole at the presets' 0.80 opacity over the Multi-Layer ring (192,192,192); the pad hole is unchanged:

  | Pair | #199 (via hole #403100) | now (via hole #1D1600) |
  |---|---|---|
  | pad hole against ring | 3.94 | 3.94 |
  | via hole against ring | 4.55 | 6.43 |
  | pad hole against via hole | 1.15 | 1.63 |

  Undrawn, the theme values themselves (`--table` on the generator): Multi-Layer against pad holes 5.71, via holes 9.89
  (6.96 before); pad hole against via hole 1.73. With Altium's own colors the pad ring against its hole is 1.78 and
  the via ring 2.37. Other theme contrasts: top copper 2.20, bottom copper 4.72, board area 11.54.
  `ui_multi_layer_preset` fails if a hole is under 3.0 against its ring. Both themes carry the same values.
- **Pour clearances** are not drawn in the board color. Painting a zone's cut-back area (outline minus fill) in the
  board color under the fill works on the zone's own layer, but a zone's layer draws above the copper of the layers
  below it in the stack, so the paint hides their tracks and pads inside every cut (a back-side track disappears for a
  clearance's width where it reaches a via): correct only if the paint goes in a layer below all copper, which means a
  new view layer and a union of every zone's cut in the stack draw order of #168. It also costs: a zone can no longer be
  recolored without re-tessellation, and the boolean per zone made loading the Jetson demo board 19 % dearer in
  processor time (2440 and 2464 ticks without, 2906 and 2893 with). Not shipped. As it stands the cut shows what is
  beneath, which on a two-layer board with both pours cut is the board-area wash.

**As built (stack draw order, #168).** The order is a pure function in `pcb/pcb_stack_draw_order.{h,cpp}`
(`StackDrawOrder` of the copper layer count, the active layer, whether the board is flipped, the setting and the
profile), and `PCB_DRAW_PANEL_GAL::applyStackDrawOrder` applies it inside `SetTopLayer`.

- **The order.** It maps Altium's Layer Drawing Order (Preferences > PCB Editor > Display), read from Altium 21.7.2 on
  2026-11-28, where the shipped default was left unchanged. Altium's list, nearest first: Multi Layer, Top Overlay,
  Bottom Overlay, Connect Layer, Current Layer, Signal Layers, Top Paste, Bottom Paste, Top Solder Mask, Bottom Solder
  Mask, Internal Plane Layers, Drill Guide, Keep Out Layer, Mechanical Layers, Drill Drawing, Visible Grids. An earlier
  reading of a mask region drawing over a track was a misread and is withdrawn. In KiCad, nearest first:
  1. The always-on-top layers KiCad already has stay as they are (Altium's Multi Layer and Connect Layer: through-hole
     pads and vias with their holes, net names, the ratsnest, the overlays and markers), and so do footprint text and
     the other layers the table puts ahead of the copper.
  2. Both silkscreens, the viewing side's nearer. Altium's list is fixed Top then Bottom and its behavior when the board
     is flipped is unverified, so the viewing side first is a choice.
  3. The active layer (Altium's Current Layer) with its sub-layers, whatever it is, unless it is a silkscreen.
  4. The other copper layers in stack order from the viewing side, the top down and the bottom up when flipped. Altium
     lists its signal layers as one entry, so this is unspecified there.
  5. Paste, then mask, the viewing side's nearer in each pair.
  6. Fabrication, courtyard and adhesive, the viewing side's first and then the other side's. Altium has no
     counterparts; this is a placement of mine.
  7. Edge.Cuts and the margin (Altium's Keep Out Layer), then the mechanical, comment, user and Eco layers (its
     Mechanical Layers), in that order. Altium's Drill Drawing has no separate KiCad layer: a drill symbol layer keeps
     drawing with the layer that owns it. Altium's Internal Plane Layers are KiCad's inner copper, listed with the
     copper. Visible Grids is KiCad's grid, which draws apart from the layers.

  Altium lets the user reorder this list; Kictium does too, see "As built (layer drawing order, #220)" below. The list
  above is the default.
- **How it is applied.** Each board layer travels with its sub-layers (copper: net names, pad and via copper, clearance,
  point and zone; the user layers and Edge.Cuts: zone and point; the rest: zone), in the order KiCad already gave them
  within one layer. The view's layer table is taken in its current order, the stack's layers are lifted out and put back
  together where the front copper's pad net names stood, and the layers take the slots the table had, so everything the
  table puts ahead of the copper stays ahead of the whole stack. Drill symbols are re-seated with the layer that owns them.
- **The active layer** is not marked top: it sits in the stack where the list puts Altium's Current Layer, below the
  overlays, so a silkscreen draws over an active inner layer, and the paste and mask draw under it. Its net names stay
  on top as they do for every layer. The active side's technical layers do not jump forward either.
- **Updates.** `SetTopLayer` runs on an active-layer change and on `SetDisplayOptions`, which a View > Flip Board goes
  through after the view is mirrored, so the flip needed no new call. `SyncLayersVisibility` runs it again when the
  board's copper layer count no longer matches the one the order was made for (a board load, Board Setup).
- **Setting.** `display.stack_draw_order` is an int in the PCB and footprint editor settings: -1 follows the profile
  (on in the Altium-style profile, off in stock), 0 is off, 1 is on. A canvas with no editor frame (dialog previews)
  keeps KiCad's order. Stock KiCad gets no order from the function and so runs its old code unchanged.
- **Tests.** `qa/tests/pcb/test_pcb_stack_draw_order.cpp`.

**As built (layer drawing order, #220).** The 16 classes of Altium's list are `LAYER_DRAWING_CLASS`
(`pcb/pcb_stack_draw_order.h`), and the stored order is a list of their keys in `display.layer_drawing_order` of the PCB
editor's settings (`PCBNEW_SETTINGS::m_LayerDrawingOrder`), one list per user that both editors read.
`StackLayersNearestFirst` walks the classes in order and each class puts its layers in, a layer already put in staying
where it went. The default order is Altium's list as shipped, which differs from the first build of #168 in one place:
Altium puts Keep Out Layer before Mechanical Layers, so Edge.Cuts and the margin now draw over the fabrication,
courtyard and adhesive layers and not under them. Top and Bottom mean the side toward the viewer and the side away from
it, so a list means the same flipped. Signal Layers are the copper layers, Internal Plane Layers those the board makes
`LT_POWER` layers (Board Setup, Board Editor Layers), so a plane can be drawn apart from the signal copper. Multi Layer,
Connect Layer, Drill Guide, Drill Drawing and Visible Grids own no board layer here: KiCad draws what they stand for in
groups of its own, so they keep a place in the list and the saved order and moving one changes nothing. A saved list is
read leniently (`LayerDrawingOrderFromKeys`): unknown and repeated keys are dropped, a missing class goes in before its
default successor, nothing saved is the default. The page is Preferences > PCB Editor > Display Options, with the list and
Promote, Demote and Default beside it; OK saves it and `PCB_BASE_FRAME::CommonSettingsChanged` seats the layers again.
Tests: `PcbStackDrawOrder` in `test_pcb_stack_draw_order.cpp` and `ui_layer_drawing_order`.

**As built (layer tab menu, #221).** The right-click menu of a tab, in the order of Altium Designer 21.7.2 (capture
round 5, `PCB_LAYER_TAB_BAR::showContextMenu`):

| Entry | In Kictium |
|---|---|
| Hide [layer], Highlight [layer] | each with the layer's color swatch. Hide is the old Hide This Layer. Highlight is the high contrast display in its hidden mode with that layer made active: the others are not drawn, so the layer stands out by luminance whatever its hue (the dimmed mode left the bottom layer's blue only 1.5 times as bright as the dimmed top layer, hidden gives 4); choosing it again puts the display back |
| Hide Layers >, Show Layers > | Hide Layers: each set of layers (copper, silkscreen, solder mask, solder paste, fabrication/courtyard/adhesive, board outline and margin, user layers). Show Layers: All Layers, Only Copper Layers, the same sets, then the layer presets |
| Layer Stack Manager... | the Layer Stack Manager (`PCB_ACTIONS::layerStackManager`, as `D` `K`). Board editor only |
| Configure Drill Symbols... | the Drill Groups dialog (`PCB_ACTIONS::showDrillGroups`), where symbols are assigned. Board editor only |
| Layer Drawing Order... | Preferences > PCB Editor > Display Options, which holds the list |
| Layer Tabs options > | Show Layer Tab Bar (the View menu's item); Altium's capture does not show what its submenu holds |
| Use Short / Medium / Long Layer Names | `aui.layer_tab_name_length`: long is the board's own layer name (the default, as before), medium KiCad's standard name (`In1.Cu`), short a few letters (`In1`, `F.Silk`) |
| Show Layer Numbers | `aui.layer_tab_numbers`, off by default: `[n]` before the name, n counting the board's enabled layers in tab order |
| Flipped | View > Flip Board's flag (`m_FlipBoardView`) |

The model (sets, name lengths, numbers) is `pcb_layer_tab_bar_model.{h,cpp}`, tested in `test_layer_tab_bar_model.cpp`.
UI cases: `ui_layer_tab_menu`, `ui_layer_tab_names`.

**As built (step 8).** The model is `pcb/widgets/pcb_heads_up_model.{h,cpp}` (no window: the lines a state says, the
routing line, the item under a point, the setting), the item is `pcb_heads_up.{h,cpp}`, and the frame side is
`PCB_BASE_EDIT_FRAME`'s `CreateHeadsUp`, `UpdateHeadsUp` and `SetHeadsUpRoute`, so the PCB and footprint editors both
have it.

- **A view item, not a child window.** The note preferred a child window, and one was built first. On a GTK canvas a
  child of the GL canvas stayed unpainted wherever it grew or moved, until it was hidden and shown again (seen under
  Xvfb with software GL, which is the only display these runs may use). The display is therefore a `KIGFX::VIEW_ITEM` on
  `LAYER_GP_OVERLAY`, which is on the overlay target the cursor shares, so a change redraws that target and not the
  scene. It is laid out in screen pixels, so it stays put when the board pans or zooms, it can never take focus or eat
  an event, and its panel is truly translucent (78 % black over a dark canvas, white over a light one, with text in the
  other of the two, so the text is told from it by luminance and the layer color is a chip outlined in the text color).
  `PCB_DRAW_PANEL_GAL::SetPersistentItem` keeps it in the view across `DisplayBoard`, which empties the view.
- **What it says.** `X`/`Y` as the status bar shows them (the user origin applied), the delta from the local origin and
  its length, the active layer and its color, grid and snap (`GAL::GetGridSnapping`, so snapping with the grid hidden
  reads right), and the net and footprint reference of what is under the cursor, all in the frame's units through
  `EDA_UNIT_UTILS::UI::MessageTextFromValue`, the status bar's own formatting. Polar mode is not reflected.
- **Updates.** It hangs off `PCB_BASE_EDIT_FRAME::UpdateStatusBar`, which every cursor move, tool event, zoom and local
  origin reset already reaches, and off `SetActiveLayer` in both editors. A state equal to the last repaints nothing;
  the item under the cursor is looked up through the view's spatial index once per move of the (snapped) cursor and once
  per change of the active layer, never per event; while the display is hidden none of it runs. A selection change
  arrives as a tool event, so it needs no hook of its own. The lookup ranks pads over vias over tracks over zones over
  footprint bodies, and an item on the active layer over one that is not, and honors layer visibility but not the
  object-kind switches. It does not refresh if the board changes under a still cursor, until the next move.
- **The routing lines** (rewritten for #218, piece 1, after Altium's `Track 45:HugNPush Obstacles [Width From: Rule Preferred]
  [Via-Size From: Rule Preferred][Thru 1:2] Gloss: Strong` and `Net Length() = ... Track[40mil x ...]`).
  `ROUTER_TOOL::updateHeadsUpRoute` hands the frame the router's own settings and sizes (`HeadsUpRouteFromRouter`) after every move,
  click, mode, size or layer command, and clears them when the route ends; the frame keeps the last one only so the display can
  draw it. **The first line** says `Track <corner mode>:<router mode>`, whether look-ahead is on (step 5), `[Width From: ...]`,
  `[Via-Size From: ...]`, `[<via type> <layer>:<layer a via goes to>]` and `Gloss: <strength>`, wrapped at commas into rows of 60
  characters. Corner mode is free-angle first, then the four corner styles; the router mode is the conflict mode (Shove stands for
  Altium's Push and HugNPush, 5.8). A source is Custom when the board design settings use the custom size, Net Class when they
  take the width, or the via size, from it and User Choice otherwise (`HeadsUpWidthSource`, the same function for both). The via
  type (Thru, Blind, Micro) is the router's sizes settings' `ViaType()`. The gloss is the router's optimizer effort, `OE_LOW`,
  `OE_MEDIUM` and `OE_FULL` as Off, Weak and Strong (`HeadsUpGlossFromEffort`). **The second line** is `Net Length(<net>) = ...`
  with `Track[<width> x <length>]`: the net's length as the board holds it, measured once when the net is first seen in a route
  (`HeadsUpHighlight`, the length calculation of the matched-length rule, vias and pad-to-die included, so never per
  move), plus what the route has fixed or moved on its net since it began (`HeadsUpFixedRouteLength`, the placer's node
  against the board; the segments of earlier clicks are in neither the board nor the placer's trace, #218), plus the
  trace being laid (`HeadsUpRouteLengths`, the placer's trace, the first line of a pair), and the track being laid is its width and
  the length of the segment on the cursor. `Shift+G` hides the net length for the session (5.8); the track stays.
- **Keys.** `Shift+H` (`pcb.Control.toggleHeadsUp`), `Shift+G` (`toggleHeadsUpFollow`) and `Insert`
  (`resetHeadsUpDelta`) are PCB-editor actions. Checked against the table and the sequence roots: `Shift+H` has no other
  owner; a sequence root is a plain letter, so none is a prefix of these. `Shift+G` is also `gridPrev`, which the
  schematic keeps, and in the PCB editors the frame's own action is promoted over a `common.` one on the same key, as
  `G` already is over `gridNext`; Altium's length gauge on `Shift+G` while routing is the router's own
  context action (5.8, #218), so following holds the key everywhere else, the length tuner included. **`Space`:** stock KiCad binds `resetLocalCoords` to it. The profile has already taken `Space` in
  both editors for the in-command rotate keys (context aliases, which run only inside a move or placement), so
  `resetLocalCoords` has had no key under the profile since step 4 and `Space` keeps only that role. **`Insert`** cannot
  go on `resetLocalCoords` itself: it is a `common.` action, and the table's rule would take `Insert` in the schematic
  from Repeat Last Item, which 6.4 keeps there. `resetHeadsUpDelta` is a `pcbnew.` action that runs `resetLocalCoords`,
  so the delta resets exactly as before and the schematic is untouched. The cost: the PCB editors lose `Insert` on the
  point editor's Create Corner, which stays in its context menu; the in-command `Insert` of the drawing tools (6.7) is
  not a profile key yet.
- **Setting.** `aui.heads_up_display` is an int in the PCB and footprint viewer settings: -1 follows the profile (on
  under Altium-style, off in stock), 0 off, 1 on; the toggle stores the opposite explicitly.
  `aui.heads_up_follows_cursor` is a plain bool, false by default, since nothing about it follows the profile. View >
  Panels has "Heads-Up Display" (a checked item) in the Altium-style menu tree and, like the layer tab bar, in the stock
  menu, off there by default, so the stock profile's behavior is unchanged. Following puts the panel 24 px below and to
  the right of the cursor, or on the other side where that would leave the canvas.
- **Cost.** Measured 2026-11-28 on the Linux Legion under Xvfb with Mesa software GL, in KiCad's `video.kicad_pcb` demo
  (8,740 tracks, 189 footprints): the model's work per cursor move (lookup, state, lines) is 15 to 19 microseconds on
  the demo boards `pic_programmer`, `tiny_tapeout`, `video` and `vme-wren` (376 to 31,024 tracks), and with the state
  and lookup computed but no repaint the CPU of a 300-move sweep did not differ from the display off. Repainting the
  overlay on each change is the cost: on that software renderer a 300-move sweep took about 21 % more CPU with the
  display on (mean 2,550 against 2,100 ticks of 10 ms; 7 to 33 % across eight alternating on and off pairs). The
  renderer redraws the whole scene's composite on every move there, so no real GPU number exists from this run; the
  display is limited to repainting when a displayed value changes, which on a snapped grid is far fewer times than the
  mouse moves.
- **Tests.** `qa/tests/pcb/test_heads_up_model.cpp`: the lines in mm, mil and inch, the routing line from constructed
  `PNS` settings in each mode and width source, wrapping, the delta after a local origin reset, the item lookup on a
  small board, the tri-state setting and its stored keys, and the actions, their keys under each profile and the key
  conflicts above. `RECKLESS_HEADS_UP_BOARD=<board file>` makes its `HeadsUpCost` case time the model on that board.

**As built (part 1 of #205, component placing and moving).** Altium's behavior is in the issue; this is what is in.

- **`M` `C`** is `pcb.InteractiveEdit.moveComponent` (`EDIT_TOOL::MoveComponent`), no longer the reference prompt of
  Get and Move (`T`, which keeps it). The tool says "Moving Component" in the status bar and the heads-up display and
  waits: a click on a footprint (the smallest body under the point, on a visible side) selects it and posts the move,
  a click on nothing keeps the prompt, `Esc` or a right-click ends it. The move then picks the part up where it was
  clicked (`m_isMovingComponent` makes `doMoveSelection` keep the cursor where it is instead of warping it to the
  part's anchor), dims everything else, and ends like any move: a click places, `Esc` puts it back, one undo reverts.
  The dimming borrows the net highlight (selected items are exempt from it) with a net no item has, and gives the user's
  own highlight back when the move ends.
- **`J` `C`, `J` `N`, `J` `P`** are `pcb.Jump.component`, `.net` and `.pad` (`PCB_JUMP_TOOL`): a small entry box
  ("Component Designator", "Net Name", "Pad"), then the cursor moves to the item through
  `WarpMouseCursor( position, true, true )`, which pans (centering the item) only when it is off screen, never zooms,
  and selects nothing. An empty designator opens "Components Placed": every part as `R40 (220k)` in natural order, a
  live filter above (`*` and `?` wildcards, case ignored, a plain word matches anywhere in the designator, value or row),
  a double-click or Enter jumps. A net lands on the pad of its first designator in natural order; a pad is `<designator>-<pad>`, split at
  every dash from the last so designators with dashes work. The lookups are in `tools/pcb_jump_targets.{h,cpp}`, with no
  window, and tested on a constructed board.
- **`J` `S`** is `pcb.Jump.string`: a box titled "Jump To String", then the cursor moves to the text's anchor, as
  captured (#205), and the text is selected. The capture says only that much, so these were decided on 2026-12-12, by
  the recommendation of the session that built it, and the owner can overturn any of them:
  - **Which texts:** free texts, text boxes, the cells of tables, and the texts and text boxes of footprints. No field
    (designator, value and the rest: `J` `C` finds designators) and no dimension.
  - **How it matches:** the text as the board shows it (variables expanded), on one line (a text box breaks its text to
    its width, so line breaks and runs of spaces count as one space), with the other jumps' filter: `*` and `?`, case
    ignored, a plain word found anywhere in the text.
  - **Which one:** the first match in reading order, top to bottom and then left to right. `J` `S` again with the same
    text steps to the next match and wraps around (the box offers the last text, so Enter steps at once), and the status
    bar says "String N of M".
  - **Selecting:** unlike the other jumps it selects what it lands on, as a text is otherwise hard to see again.
  The search is `FindJumpStrings()` and the stepping `NextJumpStringIndex()` in `tools/pcb_jump_targets.{h,cpp}`,
  tested on a constructed board.
- **`J` `A`, `J` `O`** (`Ctrl+Home`, `Ctrl+End`, as in Altium) jump to (0, 0) and to the grid origin Set Origin sets.
  The PCB editor loses `Ctrl+Home` on Zoom to All Objects (`V` `F` stays); Fit Document is `V` `D`, whose key `Home`
  `zoomCenter` already holds, and `Ctrl+PgDn` stays unbound (the table leaves it out: the schematic and the PCB editor
  would need the same common action on one key for two meanings).
- **`X`, `Y` while moving** are context aliases (`mirrorHWhileMoving`, `mirrorVWhileMoving`) of the mirror actions.
  A footprint is not in `EDIT_TOOL::MirrorableItems`, so it stays as it is and the status bar says footprints cannot be
  mirrored in place and `L` flips them to the other side (owner, 2026-11-29); text and graphics mirror as before.
- **The move lines** of the heads-up display (`HEADS_UP_MOVE`, `BuildHeadsUpMoveLines`): "Moving 1 Object(s)", the
  offset from the pick-up point, and for a single footprint its rotation since the pick-up and its side (Top or Bottom, Altium's words). The push,
  re-route and net-line fields of Altium's line come with the parts that build them and are not shown as placeholders.
- **Not in part 1:** `R`, `Shift+R` and the `Ctrl` and `Shift` alignment guides while moving, and the live DRC count (`R` is in part 3, `Shift+R` and Axes in #295 below).

**As built (part 2 of #205, net line modes and the anchor).**

- **`N` while moving** is the context action `pcb.InteractiveEdit.cycleNetLineModeWhileMoving`; being a context
  action it beats the `N` sequence root while a move runs. It cycles `NET_LINE_CONNECT_MODE` (`tools/pcb_move_modes.h`):
  Pad To Pad (the default, a line from each moving pad to the nearest pad of its net that stays), Breaks (one line
  per net, the shortest connection between the part and the rest of it: KiCad's own dynamic ratsnest) and Hidden. The
  mode lasts for the session (`PCB_BASE_EDIT_FRAME::GetNetLineConnectMode`), is read by
  `BOARD_INSPECTION_TOOL::calculateSelectionRatsnest` on every update and redrawn at once through
  `PCB_ACTIONS::redrawLocalRatsnest`, which keeps the move's connectivity data. The display's move lines say
  "Net Line Connect Mode: Pad To Pad (Press N to change mode)", Altium's wording. Moving only tracks or vias
  has no pad to draw from, so Pad To Pad shows what Breaks does.
- **`Shift+Tab` while moving several footprints** is `pcb.InteractiveEdit.toggleConnectingCopperWhileMoving`
  (Altium's capture, 21.7.2: it does not swap which part is on the cursor). It takes the copper that joins the moving
  parts to each other along with them, and a second press leaves it where it began: the display's object count goes
  from "2 Object(s)" to the parts plus the tracks, and the carried copper is highlighted. The copper is each run of
  connected tracks, arcs and vias that touches pads of at least two of the moving parts and of no other part
  (`ConnectingCopper`, `pcb_connecting_copper.cpp`); a run that also reaches a pad that stays is left out whole. The
  tracks are in the move's own commit, so one undo (or Esc) puts them back with the parts. With fewer than two
  footprints it beeps, and with no joining copper the display says so.
- **`R` while moving** (`cycleComponentPushWhileMoving`, a context action) cycles Ignore, Avoid and Push for a move of
  footprints, and the display says "Moving [Push : Ignore]" (the mode lasts the session). The parts are the boxes of their
  courtyards, or of their bodies without one, and the logic is in `pcb_move_placement.cpp`. Avoid stops the moving
  part at first contact and slides what is left along the face it met. Push moves each part a moving one overlaps by the
  least translation that clears it in the direction the move is heading, each such part pushing the parts it then
  overlaps, to at most `MAX_PUSH_DEPTH` links; locked parts are never pushed, and a push that cannot settle stops the
  move where it is. The move is made in steps of half the part's smallest side, so a fast move pushes what it crosses.
  The pushed parts are modified in the move's own commit: one undo.
- **`Ctrl` while moving suspends all snapping** (the grid and the magnetic snap), and the display's "Grid ..., snap"
  line goes until it is released. `Shift` changes nothing (Altium's capture, 21.7.2). **`Ctrl+E`**
  (`snapOptionsWhileMoving`) opens a modal panel of Altium's sixteen snap toggles at the pointer, so the part stops
  following the mouse; Esc closes it. Five are switches of KiCad's own snapping: Grids (grid snapping), Pad Centers
  (magnetic pads), Track Vertices and Track Lines (both the one magnetic Tracks setting) and Board Shape (magnetic
  graphics); Axes, since #295, is a sixth, a setting of its own (below). The other ten (Guides, Arc Centers, Intersections, Pad Vertices, Pad Edges, Via Centers, Texts,
  Regions, Footprint Origins, 3D Body Snap Points) are shown disabled with a tooltip.
- **Move Component** taken by a click on a pad grabs the part at that pad's center; Esc puts the part back and leaves the
  command asking for a part, and a second Esc ends it.
- **On-line DRC (C8)** is Preferences > PCB Editor > Editing Options > "On-line DRC", stored as `editing.online_drc`, and
  **off by default**: the scoped run of one moved footprint measured above the 100 ms budget (see the design note).
  With it on, a commit's added, removed and changed items are noted from the board's change notification, and 150 ms
  after the last commit the providers of the kinds whose Online box is ticked in the Design Rule Checker run on them.
  The markers of those items are replaced and no others; waivers are kept. It never starts while a mouse button is down,
  and a run that passes 250 ms shows a DRC box (Violations, Checking, a bar, Cancel) and the status bar says
  Checking. A click or a key during a run cancels it (the markers found so far stay, and the status bar says the run
  was incomplete); a commit during a run supersedes it and the whole is done again. Accepting the rules editor with
  a changed rule checks the whole board. Every kind that can run on-line is on until it is turned off.
- **`Shift+R` while moving footprints is Component Re-route** (#295), `pcb.InteractiveEdit.toggleComponentRerouteWhileMoving`
  (a context action; the display says "Moving [Component Re-route : Off]" or "On"). Re-route On means the router's
  footprint drag (`ROUTER_TOOL::InlineDrag`, the "Drag" actions' footprint case) carries the move, so the tracks on the
  parts' pads follow them. **The move and the drag are two loops, not one, so Shift+R hands over between them** rather than
  switching live: the move puts the board back as it was picked up (`Move()` reverts its commit, as for Esc), and posts
  the router's drag with a `MOVE_HAND_OVER` (the offset so far) on the frame; the drag starts with its origin at the
  pick-up, `p = cursor - offset`, and primes itself to the cursor, so the part has not moved on the screen. Shift+R in the
  drag (the router's `cycleRouterModeWhileRouting` alias, which arrives as `cycleRouterMode`) stops it without
  committing and posts the move the same way, with the drag's offset, which the move applies as its first step from
  the reference point. **Nothing is committed in either hand-over, so the drop (a click) is one undo step whichever loop it
  ends in**, and Esc in either puts everything back (Move Component asks for another part, as before). The setting
  lasts for the session, on the frame: with it On a move of footprints starts on the router's drag at once. It applies
  to footprints with copper pads, in the board editor, moved as they are. A part rotated or flipped in the move
  is handed over as it is turned (#424): the hand-over carries each such footprint's pose at the pick-up (`MOVE_HAND_OVER::poses`),
  and the receiving loop applies it once, before the offset, so the drag starts from the orientation and the move that
  follows keeps it, in both directions. In the drag, which routes the part as it is, the footprints' undo images are
  how they were picked up, so the drop is still one undo step and Esc puts them back unturned. Rotating or flipping
  inside the router's drag is not offered, and **Ctrl+E opens there too** (`snapOptionsWhileDragging`, the router's own twin of `snapOptionsWhileMoving`, since a key goes to the tool that owns the action and the move's tool has left the stack). Move Individually and moves with Shift+Tab's carried copper stay plain moves.
- **Axes (Ctrl+E) is an alignment of the pick point** (#295, `pcb_axis_alignment.{h,cpp}`): with it on, the point being
  carried takes the x of the nearest hotspot column and the y of the nearest row within ten screen pixels, each
  axis on its own. Hotspots are the centers of the pads and vias and the ends of the tracks on visible layers that
  stay (the object snaps of Pad Centers, Via Centers and Track Vertices are not consulted, Axes is its own switch, off
  until turned on, and lasts for the session on the frame). A thin line runs from each aligned hotspot to the point, with a
  small ring at the point, drawn white or black, whichever has the higher contrast ratio with the canvas (luminance, not
  hue), and the status bar's tool field names the objects in brackets, "[Pad R1-2] [Via]". It works in the move and in the
  router's drag. Ctrl, which suspends snapping, suspends it. The guides of Altium's Guides snap are not built.
- **Not built yet:** the live DRC count while an object is dragged.

<a id="routing-history"></a>

### 5.8 Routing

All by rebinding unless marked new. Target keys are in section 6.4.

- `Space` posture, `Shift+Space` corner mode cycle, `Shift+R` router mode cycle (give `CycleRouterMode` a key and
  put the mode in the HUD line), `Backspace` undo segment, `Enter` click, `Tab` size dialog.
- Layers: numpad `+` and `*` → `layerNext`, numpad `-` → `layerPrev`; mid-route they insert the via already. Idle,
  Altium's `+`/`-` walk every visible layer and `*` walks signal layers only; KiCad's `layerNext` walks copper only.
  Add `layerNextVisible`/`layerPrevVisible` for idle `+`/`-` (new, small). `Ctrl+L` → `SelLayerAndPlaceVia`.
- Widths: `3` → `trackWidthInc`, `4` → `viaSizeInc`. `Shift+W` and `Shift+V` open the track-width and via-size
  lists at the cursor (new actions that pop up the existing `TRACK_WIDTH_MENU`, split into its two halves).
  KiCad's width comes from the net class or from the list ("use net class values" is in that menu), which is a
  fair match for Altium's width source. The length tuner's `1`-`4` move.
- `1` toggles look-ahead: a new action that flips `fix_all_segments` for the session and shows it in the HUD.
  The owner routes with look-ahead off, so a click commits everything up to the cursor: leave `fix_all_segments`
  at its default, true.
- `Shift+D` toggles `remove_loops` (new action). `9` → `routerContinueFromEnd`. `2` → place a via and stay on the
  layer, as Altium's does (#219): `PlaceViaStayOnLayer` is the router's through-via command with a `STAY_ON_LAYER`
  flag, which skips the layer change that normally follows the click that places the via. The other via commands
  (`V`, `Ctrl+L`, numpad `+`, `*`, `-`) still continue on the other side.
- Conflict modes: Altium's Push and HugNPush both map to Shove; Walkaround to Walk around; Ignore to Highlight
  collisions with "allow DRC violations"; Stop at first obstacle to Highlight collisions without it. Jumping over
  obstacles and shoving vias are settings in the router dialog (`O` `T`, section 6). The router starts in Shove
  (#179): the `tools.pns.mode` setting is -1 by default, which follows the profile (Shove), and 0, 1 or 2 name Highlight
  collisions, Shove or Walk around outright. Choosing a mode in the router stores it, and it is kept.
- `Ctrl+Shift`+wheel changes the active layer (#179): idle through the visible layers as `+` and `-` do, and while
  routing as numpad `+` and `-` do, which inserts the via (`PCB_ACTIONS::LayerActionForWheel`). Wheel down is the next layer,
  toward the bottom, and wheel up the previous, as Altium's does.
- Finishing: `Ctrl`+click attempt finish (5.6); right-click or `Esc` drops the route and stays in the tool;
  "use starting track width" in the width menu is Altium's pick-up-width-from-existing-routes and should start on;
  starting a route with a click on a pad, track or empty space is unchanged.
- Dragging: a mouse drag on a track uses `editing.track_drag_action`, default 45-degree drag, which matches. `M`
  sequences are in section 6.
- Footprints: in the move loop `Space`/`Shift+Space` rotate and `L` flips to the other side (context aliases).

**As built (step 5).** Nothing here changes the stock profile: every key below is in `altium.hotkeys` (default.hotkeys since #899), and every new action has no
key of its own, so it is reached by no key in stock KiCad. A key means one thing idle and another in the router because it is
bound to an action of the router tool (`pcb.InteractiveRouter.`), which `RunHotKey` prefers while that tool is on the stack,
and the global action that held the key idle stays where it was.

- *Router actions that already existed, rebound:* `Space` is `SwitchPosture`, `Shift+Space` `SwitchRoundingToNext`, `2` `PlaceVia`,
  `9` `ContinueFromEnd`, `Ctrl+L` `SelLayerAndPlaceVia`, `Tab` `CustomTrackViaSize` (step 4). `Backspace` (`UndoLastSegment`) and
  `Enter` (`cursorClick`, which the loop handles as a click) are the keys KiCad has, and the table does not touch them.
- *Aliases (step 4's `ForwardTo`) owned by the router tool,* each running the global action it forwards to:
  `cycleRouterModeWhileRouting` (`Shift+R` to `CycleRouterMode`, which has no key of its own), `trackWidthIncWhileRouting` (`3`),
  `viaSizeIncWhileRouting` (`4`), and `layerNextWhileRouting` and `layerPrevWhileRouting` (numpad `+` and `-`, and `+` and `-`).
  **Widths** (the owner, 2026-11-28): `3` and `4` step to the next track width and the next via size, as `W` and `'` do in stock
  KiCad; they do not cycle where the width comes from. The sources are chosen in the width menu (`Shift+W`), and the display shows
  which is in force.
- *New actions of the router tool:* `ToggleLookAhead` (`1`), `ToggleLoopRemoval` (`Shift+D`), `ShowTrackWidthMenu` (`Shift+W`)
  and `ShowViaSizeMenu` (`Shift+V`). The two menus are `TRACK_WIDTH_MENU` shown at the cursor, the first with its track widths and
  the three ways to choose them (starting track, net class, custom), the second with the via sizes; both change the same board
  design settings as the menu does and refresh the route. They are context actions so that idle `Shift+W` (previous track
  width) stays as it was and `Shift+V` (cycle layer pair presets, since given to Browse Violations, piece C6) is the idle key of
  the checker's Messages; the table binds both explicitly.
- *Look-ahead* is the router setting `fix_all_segments` the other way round: look-ahead off, the default, fixes everything up to
  the cursor on a click, as the owner routes. `1` flips it for the session only. `PNS::ROUTING_SETTINGS` holds the choice beside the
  parameter and never stores it (`GetFixAllSegments()` is what the placers read; `GetStoredFixAllSegments()` is the parameter, and
  is what the router settings dialog shows and writes, and only when its box was changed). The display's routing line says
  `look-ahead on` or `look-ahead off`. `Shift+D` flips `remove_loops` itself, so it is stored with the router's other settings, as
  the conflict mode cycle is.
- *`2` and the via.* KiCad's via continues on the paired layer, where Altium's `2` stays on the layer; a stay-on-layer via is a router
  change, not made. The difference is the one place where a key does what its label says and not what Altium's does.
- *Layers.* `layerNextVisible` and `layerPrevVisible` (new, global) step through the layer tab bar's order (`LayerTabOrder`: every
  layer shown in the Appearance panel, copper first, then the technical and user layers), wrapping, with a hidden layer skipped
  (`SteppedVisibleLayer`, a function of the layer sets). They hold numpad `+` and `-` and `+` and `-`. The numpad `*` and `Shift+*`
  walk the copper layers (`layerNext` and `layerPrev`), idle and while routing. While routing, `+` and `-` are `layerNext` and
  `layerPrev`, which insert a via. Whichever path, the active layer is set through `SetActiveLayer`, which updates the layer tab bar
  (through the Appearance panel's `OnLayerChanged`) and the display, so both follow.
- *Use starting track width.* The project's `board.auto_track_width_mode` (project local settings) is an int: -1 follows the profile,
  0 is off and 1 is on. Following, the Altium-style profile has it on and the stock profile keeps the older `board.auto_track_width`
  switch, which is still written, so a stock user's saved choice survives. It is written as 0 or 1 only when the user has changed
  it (the former `AutoTrackWidthSettingToStore` helper), so a project that is only opened keeps following. A project with
  neither key starts with it on in both profiles, as it always did.
- *`Ctrl`+click* while routing attempts to finish, by the same code as `AttemptFinish` (the former `DoesClickAttemptFinish` helper:
  Ctrl alone, Altium-style profile only). Right-click and `Esc` are step 4's.
- *Length tuning* has its own keys (6.7). The drawing tool runs the tuner, so the aliases are its (`pcb.InteractiveDrawing.`):
  `,` and `.` step the amplitude down and up (`amplDecreaseWhileTuning`, `amplIncreaseWhileTuning`), `3` and `4` the spacing down and
  up (`spacingDecreaseWhileTuning`, `spacingIncreaseWhileTuning`). **`1` and `2` are the miter** (#218, piece 2): Altium's
  Decrease and Increase Miter by Increment. KiCad's tuner has no miter of that name but it has the corner radius, the "Corner
  radius" percentage of the meander settings (`PNS::MEANDER_SETTINGS::m_cornerRadiusPercentage`, 0 to 100, 80 by default,
  the dialog's own setting and the pattern's own property), so the miter is that: `1` and `2` (`miterDecreaseWhileTuning`,
  `miterIncreaseWhileTuning`, aliases of the new global actions `pcb.lengthTuner.MiterDecrease` and `MiterIncrease`, which
  have no key in stock KiCad) step it by ten points, clamped (`PNS::SteppedCornerRadiusPercentage`), set it on the pattern being
  sized and store it as the tuner's default as the spacing does, so the preview redraws at once and the next pattern starts with
  it. It is the rounded corner's radius (or the chamfer's cut), as the tuner draws it; a pattern too tight to round further
  looks the same. The stock `1` to `4` (global) have no key under the profile. They replace step 10's `amplIncreaseWhileTuning`
  on `3`. The drawing tool is on the stack for its other drawing commands too, so these keys are inert there, and idle `3` is
  still the 3D viewer.
- *Differential-pair extras* (#218, piece 2). **`Shift+B` and `Shift+6` are built; `5` is not.** KiCad's pair has one list of
  dimensions (width, gap, via gap) beside the net class's and a custom pair, and no separate sources for the width and the gap, so
  Altium's three source keys are two: `Shift+B` (both sources) is `CycleDiffPairSizes`, which steps the list as `3` does while a
  pair is routed (`BOARD_DESIGN_SETTINGS::CycleDiffPairDimensions`: net class, each entry, round again), and `Shift+6` (the gap
  source) is `CycleDiffPairGap` (`CycleDiffPairGap`): the net class's gap, then each different gap the list offers, round again,
  with the width and via gap kept as they are, which is a custom pair unless it is the net class's own width and gap again.
  Both are context actions of the router that do something only while a pair is routed (idle they mean nothing, bar that
  `Shift+B` was Place Design Block, which the table binds again so that idle it still is), and they appear in the router's context
  menu while a pair is. The routing line of the heads-up display says the pair's gap and its source, `[Gap 0.1800 mm From: Net
  Class]`, as Altium's does. **`5` (cycle via pattern) is not built**: Altium's pattern is the arrangement of the two vias of a
  pair where it changes layer; KiCad's router places a pair's two vias as one fixed shape next to each other, set by the pair's
  gap and via gap, and has no other arrangement to cycle to, so a key would have nothing to do. A second arrangement is a
  change of the pair placer's via geometry, and not made. Not bound either is `6` (change via type); the length gauge, the
  gloss effort and the accordion are in the next item.
- *Subnet swapping* (#218, piece 2). KiCad's router does have Altium's "target": the ratsnest line from the end of the route to
  the nearest unconnected item of its net, which is also where an attempt to finish (`Ctrl`+click, `/`) goes. `Shift+T` (Swap
  Target Subnet, `SwapTargetSubnet`) makes the target the next nearest unconnected item, as often as pressed and round again
  (`PNS::TOPOLOGY::SetTargetRank`, the router's `TargetSubnetRank`), and the ratsnest line and the attempt to finish follow it.
  `Shift+C` (Enable Subnet Swapping, `ToggleSubnetSwapping`) is a check item, on by default as in the capture's popup; with it
  off, `Shift+T` does nothing and the target is the nearest. A new route starts at the nearest. The candidates are the unconnected
  items of the net, each at its nearest anchor, ranked by distance and then by place, so the order does not depend on memory.
  Where Altium's subnet means a group of pins that its net topology joins, KiCad's means an unconnected item, as its ratsnest has
  it: for a net of pads that is the same. Both are context actions of the router. Idle, `Shift+C` is clear highlight, which the
  table binds already, so with the router on the stack and no route running `Shift+C` runs that itself, and `Shift+T` (stock
  Optimize Selected, moved to Ctrl+Alt+G by the table) has no meaning. Both are in the router's context menu while routing.
- *Gauge, gloss and accordion* (#218, piece 1), three context actions of the router tool, none with a key in stock KiCad:
  `Shift+G` is `ToggleLengthGauge`, `Ctrl+Shift+G` (Altium's Shift+Ctrl+G) is `CycleGlossEffort` and `Shift+A` is `StartAccordion`.
  **Which key means what:** `Shift+G` is idle the heads-up display following the cursor (5.7) and `Ctrl+Shift+G` the grid overrides;
  the table binds both to their own actions already, so nothing is given back. The router is on the tool stack with no route
  running too (after `P` `T`, before the first click), and a key bound to a context action runs it there, so the two toggles run
  the idle action themselves when `RoutingInProgress()` is false: `Shift+G` still makes the display follow the cursor and
  `Ctrl+Shift+G` still toggles the grid overrides, and `Shift+A` has no idle meaning. *The gauge* is the net-length half of the second
  heads-up line, shown by default and hidden for the session (a member of the router tool, not a stored setting): in Altium's
  capture the gauge is that readout, so no on-canvas drawing is built. *The gloss* steps the stored optimizer effort
  (`tools.pns.effort`, the router dialog's setting), Off, Weak, Strong and round, as the conflict mode cycle steps and stores the
  mode, and places the head of the route again so the picture follows; Weak is KiCad's default. **The accordion hands over, it does
  not run inside the route:** KiCad's tuner is the drawing tool's picker (`DRAWING_TOOL::PlaceTuningPattern`), which hovers a
  track, takes one click to start the pattern on it and a second to size it, and its `PNS::ROUTER` is the generator tool's own, not
  the interactive router's. `Shift+A` therefore finishes the route as laid (the code of a double-click), leaves the route loop,
  and runs `tuneSingleTrack` (`tuneDiffPair` for a pair) followed by a refresh of the preview, so that the track just laid, under
  the cursor, is already the one picked. That needs no change of the router; what Altium does beyond it, growing the accordion from
  the live end of an unfinished route, would be one, and is not built.
- *Keys the table takes and gives back.* A key the table binds is taken from every other action of the editor. The new router keys
  would have taken `Shift+R` (`rotateCw`), `Shift+W` (`trackWidthDec`), `Shift+V` (`layerPairPresetsCycle`), `Ctrl+L`
  (`lengthTunerSettings`) and `9` (`tuneSkew`) from idle editing, so each is bound again to its own action. Idle, those keys are
  what they were; a router on the stack prefers its own. Not given back: the footprint editor's `Ctrl+L`
  (`common.Control.libraryTreeSearch`, focus the library tree's search box), which is common to every editor and cannot be rebound
  for one, and the stock `1` to `4` of the tuner, above. `Ctrl+Shift`+wheel changing the layer (5.6) is not part of this step.
- *Tests.* `qa/tests/pcb/test_routing_keys_profile.cpp`: every new action registered and bound under the profile only; each key
  to the action it reaches with the router, the tuner and nothing on the tool stack (through `ACTION_MANAGER::ChooseContextAction`,
  which `RunHotKey` uses); the session look-ahead against the stored setting. `test_layer_tab_bar_model.cpp` has the layer stepping,
  `test_menu_accelerators.cpp` the tri-state setting and the click, `test_heads_up_model.cpp` the routing line.

<a id="schematic-history"></a>

### 5.9 Schematic

- Keys by rebinding: `Space`/`Shift+Space` rotate, `X`/`Y` unchanged, `Tab` properties, `Space` posture while
  wiring, `Shift+Space` wire mode (unchanged), `Backspace` (unchanged), `PgUp`/`PgDn` zoom at the cursor, `Home`
  center on the cursor, `End` redraw, `Ctrl+PgDn` fit all, `Ctrl+R` duplicate, `Ctrl+M` measure, `Shift+C` clear
  highlight, `F11` Properties panel. Sheet navigation leaves `PgUp`/`PgDn` for `Alt+PgUp`/`Alt+PgDn`.
- **Dragging.** Keep KiCad's default, a mouse drag keeps wires attached. The owner runs Altium with "Always Drag"
  on, so this is already the habit. Add Altium's modifier as its inverse: `Ctrl`+drag does the other one (move without wires when
  rubber-banding is the default, and the reverse when `drag_is_move` is on). During a drag `Space` rotates and
  `Ctrl+Space` flips the posture of the attached wires. Today `Ctrl`+drag adds to a box
  selection; under the profile that meaning goes (Shift already adds). Hook: `SCH_SELECTION_TOOL::Main`, where the
  drag action is chosen.
- **Sticky placement.** Under the profile the part chooser's "place repeated copies" starts checked, and after a
  wire ends the wire tool stays active (it already does when started from the menu or a key; auto-started wires
  exit after one, which is right).
- **Net labels.** Altium puts a label on the cursor at once with the last name, its trailing number incremented,
  and `Tab` edits it before placing. KiCad opens the dialog first. Under the profile `createNewLabel` skips the
  dialog when there is a previous label of that kind, attaches a copy with the text incremented
  (`drawing.repeat_label_increment`), and `Tab` opens the dialog. Clicking on a wire that already has a name still
  takes that name. The first label of a session opens the dialog, as now.
- **Ports.** In a hierarchy Altium's port is KiCad's hierarchical label and its sheet entry is the sheet pin; in a
  flat multi-sheet design a port behaves like a global label. `P` `R` places a hierarchical label and `P` `C`
  (off-sheet connector) a global label (the owner's designs use sheet symbols with sheet entries); both are in the Place menu under their KiCad names with Altium's mnemonic.
  Power ports are power symbols (`P` `O`); add a submenu of the most used ones (GND, the supply rails found in the
  schematic) the way the Active Bar does.
- **Editing text in place.** New: `F2`, or a second slow click on a selected field or label, opens a borderless
  text control over the text on the canvas; `Enter` commits through the normal commit path, `Esc` abandons. Fields
  of symbols, labels, and plain text; multi-line text keeps the dialog. This is the largest schematic item and can
  land after everything else; until then double-click and `Tab` reach the dialog. The owner has in-place editing
  switched on in Altium and uses it, so it is wanted, not optional.
- **Selection.** Unchanged, since it already matches: click, `Shift`+click, drag left-to-right for inside,
  right-to-left for touching. `S` and `X` sequences map to the existing select actions.

**As built (step 9).** The decisions are small functions (since inlined at their callers) (`ShouldDragWithWires`,
`IsCtrlDragInversion`, `IsBoxSelectionAdditive`, `IsRepeatedPlacementDefault`, `IsLabelRepeated`,
`NextRepeatedLabelText`) and `ACTIONS::NudgeOffset`, tested in `qa/tests/common/test_schematic_behaviors.cpp`; the
stock profile gives the same answers as before for all of them.

- *Ctrl+drag.* In `SCH_SELECTION_TOOL::Main` a drag with Ctrl and no Shift is no longer routed to a box selection by
  the exclusive-or modifier; the drag action is `ShouldDragWithWires( profile, drag_is_move, Ctrl )`, so Ctrl gives
  the other of Move and Drag in both settings. Ctrl+Shift stays the subtractive box. A box no longer adds with Ctrl
  alone in the schematic editor (`SELECTION_TOOL::ctrlDragMayInvertDragAction`, so the PCB editor keeps its Ctrl); the
  symbol editor only ever moves and is unchanged. A move that Ctrl started ignores the held Ctrl for grid snapping until
  the key is let go (as for a paste), since Ctrl otherwise switches snapping off.
- *Space and Ctrl+Space during a drag.* `Space` rotates: the drag runs in the move tool, whose step 4 aliases
  (`sch.InteractiveMove.rotateCCWWhileMoving`) already apply. **`Ctrl+Space` is not built, and Altium does nothing there either (#184).** The wires of a drag
  have no posture to flip: the move tool builds their corners as the pointer moves (`performItemMove` splits each
  step into an X move and a Y move and `orthoLineDrag` adds the bends), and the wiring tool's `switchPosture` works on
  a stored segment pair in that tool's loop. Flipping the corner of a dragged wire means changing that order of
  moves, which has to be redesigned with the drag's bend merging and is left open.
- *Sticky placement.* The symbol chooser's "Place repeated copies" is a checkbox of the dialog and is not stored, so
  there is no setting; it starts checked under the profile (`IsRepeatedPlacementDefault`) and the user can still clear
  it for that placement. The design block pane's own checkbox is unchanged. A wire tool started from the menu or a key
  already stays active after a wire ends (`quitOnDraw` is set only for wires started by clicking a wire end), so
  nothing changed there.
- *Net labels.* `createNewLabel` remembers the text of the last local, global and hierarchical label placed in the
  session, each kind on its own. Under the profile the next label of that kind skips the dialog and gets the text
  incremented by `drawing.repeat_label_increment`; text with no trailing number is repeated unchanged. `Tab` while the
  label is on the cursor opens its dialog (the step 4 alias for properties). A wire that already has a net name still
  gives the label that name, ahead of the repeat. The first label of a session opens the dialog. The label is created
  by the first click, as in stock, and placed by the second, which is one click more than Altium's label that is on
  the cursor at once: creating it earlier would skip the wire's name. Directive labels (net class flags) carry fields,
  not a name, and always open the dialog; a sheet pin follows its hierarchical label as before.
- *Nudge.* Eight new actions, `common.Interactive.nudge{Up,Down,Left,Right}` and the same with `Fast`, have no stock
  key; the table binds them to `Ctrl`+arrows and `Ctrl+Shift`+arrows, which the cursor-fast actions held in stock
  (this table has those on `Shift`+arrows). They are common actions because 6.2 and 6.4 both give them, handled by
  `SCH_MOVE_TOOL::Nudge` (the schematic and symbol editors) and `EDIT_TOOL::Nudge` (the PCB and footprint editors). A
  step is one grid step of the selection's grid; ten for Fast. In the schematic wires follow by the same rule as a
  mouse drag (they follow unless `drag_is_move` is on) and the nudge is one undo step, "Nudge". On the PCB it
  translates the selection like Move Exactly, without rubber-banding. Only a selection is nudged; an item merely under
  the pointer is not. No key of 6.2, 6.4 or 6.7 was in conflict; the conflict tests in `qa_common` check the table.

**As built (step 11).** In the schematic editor, `F2` on the one selected field, label, sheet pin or single-line text, or a
slow second click on it, opens a borderless single-line box over the text. Nothing is in the PCB editor.

- *Model.* `SCH_IN_PLACE_TEXT` (`sch/interaction/`) decides what is edited (`KindOfType`, `IsEditable`), gives the
  starting text and stages the edit in a `SCH_COMMIT` the tool pushes once, so one edit is one undo step; Esc never calls
  it. It follows each dialog's own conversions: a field goes through `GetFieldValidationErrorMessage` and the
  reference's `BaseRefFromUser`, text variables are converted, a label or sheet pin is escaped and may not be empty
  (the dialog's messages), and the value, footprint and datasheet of the other units of a package follow. That text
  setting and the unit sync are now two functions the field dialog calls as well, so the two paths cannot drift.
  Edited: symbol, sheet and label fields (not a sheet's file name, a global label's intersheet references, or a power
  symbol's footprint), local, global and hierarchical labels, sheet pins, `SCH_TEXT`. Multi-line text, text boxes and
  directive labels keep their dialog. A power symbol's value is its net name and is edited like any value, as the
  "edit value" command already allows.
- *Keys and ending.* `Enter` commits; `Esc` abandons, adds nothing to the undo list and clears the selection, as Altium
  does; `Tab` does nothing; a click on the canvas or losing the focus commits. Unlike Altium, which adds an empty undo
  step, an unchanged text commits nothing. A refused text (empty reference or label) shows the dialog's message and
  the box stays open. The focus returns to the canvas whichever way it ends.
- *The box.* `SCH_IN_PLACE_EDITOR`. It does not follow pan and zoom: **any change of the view's center or scale closes
  it, committing.** It is a borderless window of its own over the canvas, not a child of it: the canvas draws in a
  native OpenGL surface that a child control is not drawn over (seen on Linux/GTK). Font height is the text's on-screen
  height held between 16 and 40 pixels; width covers the text with room for a few more characters; colors are the
  system text-entry colors, replaced by black on white or white on black when their luminance differs by less than 0.45.
- *Starting.* New action `sch.InteractiveEdit.editTextInPlace`, no stock key, `F2` in `altium.hotkeys` (default.hotkeys since #899) (stock KiCad has
  `F2` on Zoom Out, which the profile moves to `PgDn`; on macOS it was free). With nothing or several items selected,
  or while another tool runs, it does nothing. The slow second click is `IsSlowSecondClick`: the
  click lands on the only selected item, later than the system double-click time and within 3 s of the click before, the
  pointer within the drag threshold; `SCH_SELECTION_TOOL` asks it after a plain click's selection, so double-click,
  Ctrl+drag and the disambiguation menu are untouched. With a single symbol selected, `F2` edits its value field in place
  (`SCH_IN_PLACE_TEXT::ValueFieldToEdit`), since a value drawn inside the symbol's body cannot be clicked on by itself; a
  symbol whose value field is hidden or empty gets a status bar message and no box. The slow second click does not do
  this: it leaves a symbol alone.
- *Setting.* `input.in_place_editing` in the schematic settings is an int: -1 follows the profile (on under the Altium-style
  profile, off in stock), 0 off, 1 on. Preferences > Schematic Editor > Editing Options has "Enable in-place
  editing", which writes 0 or 1 only when the user changes it. It gates both ways of starting.
- *Open.* The action is in no menu. `F2` on a whole symbol does nothing. High-DPI placement was not tried.

<a id="three-d-viewer-history"></a>

### 5.10 3D

Step 1, small: `3` in the PCB editor shows the 3D viewer and `2` in the viewer raises the PCB editor (new action
`EDA_3D_ACTIONS::showPcbEditor`). Under the profile the viewer hides instead of being destroyed on close, so the
camera survives, and "live 3D refresh" defaults on. View keys in the viewer: `0` top, `9` rotate 90 degrees about Z
(a new action; today's rotate actions use the configured increment), `8` isometric (new preset), `Ctrl+F` flip
(`flipView`), `PgUp`/`PgDn` zoom. Mouse: `Shift`+right-drag orbits and right-drag pans (orbit is hard-coded to
left-drag in `HIDPI_GL_3D_CANVAS::OnMouseMoveCamera`; add the modifier path and keep left-drag).

**As built (step 10).** Keys, all in `altium.hotkeys` (default.hotkeys since #899): `3` is `common.Control.show3DViewer` (so it is taken in every editor, including from the
PCB editor's length tuner amplitude key, which a context alias gives back, below), and
in the viewer's own scope `3DViewer.` `2` is `showPcbEditor` (raises the editor that owns the viewer and changes neither
view), `0` `viewTop`, `9` `rotateZ90`, `8` `viewIsometric` and `Ctrl+F` `flipView`; `PgUp` and `PgDn` zoom the viewer through
the common zoom actions the table already binds. `rotateZ90` and `viewIsometric` are new `3DViewer.Control` actions with no stock key, and
both are in the viewer's View menu. `rotateZ90` turns the board exactly 90 degrees about its own Z, clockwise seen from above
like Rotate Z Clockwise (`CAMERA::QuarterTurnAboutZ()`); `viewIsometric` is the front view turned 45 degrees toward the right view
and tilted so that the line of sight is 35.264 degrees above the board (`CAMERA::IsometricRotation()`), which foreshortens
the three axes equally. `2` is not bound in the PCB editor, which is already 2D there, and the stock `2` (the tuner's spacing key) keeps it.
**What `3` does while a command runs.** `ACTIONS::show3DViewer` has a hotkey condition in the PCB and footprint
editors (the former `MayRunIdleKey` helper), so under the profile it runs only with the tool stack empty. While the router
runs, `3` is its own (the next track width, 5.8, step 5), and while the length tuner runs, which is the drawing tool, it steps the
spacing down (also 5.8): both are context aliases, which `RunHotKey` prefers over the global key while their tool is on the stack.
(Until step 5 `3` held the tuner's amplitude up through `pcb.InteractiveDrawing.amplIncreaseWhileTuning`, now on `.`.) Idle, `3` is the 3D viewer. **Camera:** closing the viewer hides it when the close can be
vetoed (the former `ShouldHide3DViewerOnClose` helper: the user's close, the menu's Close); the editor's close, and a board's or
project's, force it and destroy it as before, and a viewer that is hidden when the editor loads another board is handed
the new one at once (`PCB_BASE_FRAME::SetBoard`) and is not redrawn while hidden (`Update3DView`), only marked for a reload.
**Live refresh** is the int `pcb_display.live_3d_refresh_mode` (-1 follows the profile, 0 off, 1 on) beside the older bool
`pcb_display.live_3d_refresh`, which is read for the stock profile so a saved choice survives and is still written; the
preference box writes both only when the user changes it, so an untouched box keeps following the profile. **Mouse:**
`HIDPI_GL_3D_CANVAS::OnMouseMoveCamera` asks `Camera3DDragMode`: left orbits, Shift+right orbits under the
profile, right and middle pan by their own settings. The context menu is unaffected: the dispatcher turns a right
press that moved into a drag, not a click, and the viewer's own `m_mouse_was_moved` guard, which stops the menu after a pan, covers
a drag too short for that.

Step 2, larger: show the 3D canvas inside the PCB frame in place of the 2D canvas, so `2` and `3` switch one
document's view as in Altium. `PANEL_PREVIEW_3D_MODEL` shows what an embedded canvas needs: its own
`BOARD_ADAPTER`, camera, tool manager and dispatcher. Swap the visible AUI center pane rather than showing both;
route keys to whichever canvas is shown; make a click in the docked canvas select in the board directly (today's
cross-probe path assumes the separate frame). The owner will decide after step 1 has been used for a while whether this is
worth its cost; don't start it before then.

Models: the footprint editor's Place menu gets "3D Body" (`P` `B`, opens the 3D Models tab with a new extruded
body) and "3D Model" (`P` `O`, the same tab's add-model path); Tools gets "Manage 3D Bodies". The importer turns
Altium's extruded bodies into `PCB_3D_BODY`s (#206), each with its own polygon, heights, side and color, and a footprint
keeps, draws and exports all of its bodies. Decision (owner, 2026-12-12): the outline is a token of its own inside the
body, so a file that carries one does not open in KiCad; outlines on user layers, which KiCad would open, were the
alternative. The token is written only when a body has an outline. The 3D Models tab still edits the first body.

<a id="panels-and-toolbars-history"></a>

### 5.11 Panels and toolbars

Low priority, after the keys. Under the profile: the Properties panel docks on the right, and with nothing selected
it could show document options (grid, units, snap, and the selection filter, which is a separate pane today); the
drawing toolbar's default order follows the Active Bar (filter, move/select/align groups, part, wire and net tools,
power ports, sheet tools, text, graphics; on the PCB: component, route group, via/pad, pour, keepout, dimensions,
text, graphics), by branching in `DefaultToolbarConfig`. `F11` toggles Properties, `F12` the selection filter,
`Shift+F12` the Search panel, `F4` hides and shows all panes, `Alt+F5` full screen.

**As built (step 12).** Altium's Active Bars were read from its resource files and its running UI on 2026-11-28; each
of its buttons is a drop-down that shows its first entry, and the toolbars here are built the same way: a group is one
button whose menu lists its actions.

*Drawing toolbars.* Under the profile, `DefaultToolbarConfig` of the PCB and schematic editors returns the Active Bar's
order for the right-hand (drawing) toolbar, from `pcb/interaction/pcb_toolbar_altium.cpp` and
`sch/interaction/sch_toolbar_altium.cpp`; stock's code is untouched, and a toolbar the user has customized (stored
in the toolbar file) still replaces the default, because that is decided before the default is asked for.
Every action of stock's drawing toolbar is in the profile's, which a test asserts; one with no slot in the Active Bar
is in the nearest group (the local ratsnest with Select, the router and zone menus kept, the sync-sheet-pins action
with Sheet symbols, the constraints, origins, points and Measure after the Active Bar's own buttons).

| PCB, in order | KiCad's actions |
|---|---|
| Selection Filter | the filter pane (new action, below) |
| Move | Move, Drag 45 Degree, Drag Free Angle, Break Track, Move Exactly, Move With Reference, Rotate, Flip |
| Select | rectangle, lasso, Select Connection, Local Ratsnest |
| Align | left, right, center X, distribute horizontally (centers, gaps), top, bottom, center Y, distribute vertically |
| Components | Place Footprint |
| Routing | single track, differential pair (the router settings menu) |
| Length tuning | single, differential pair, skew, phase skew |
| Pad/Via | via, via stack, via stitching area |
| Polygons, Keepout | zone (the fill menu), rule area |
| Dimensions | aligned, orthogonal, radial, leader, center |
| String | text, text box, table, barcode |
| Drawing tools | line, arc group, circle group, rectangle, polygon, Bezier, image, constraints, delete |

| Schematic, in order | KiCad's actions |
|---|---|
| Selection Filter | the filter pane |
| Move | Move, Drag, rotate both ways, mirror both ways |
| Select | rectangle, lasso, Select Connection, Highlight Net |
| Align | left, right, center X, top, bottom, center Y, align to grid |
| Part | Place Symbol |
| Nets | wire, bus, bus entry, net label, junction |
| Power ports | Place Power Symbol |
| Sheet symbols | sheet, sheet pin, sync sheet pins |
| Connectors | hierarchical label, global label |
| Directives | class label, no-connect, rule area |
| Text | text, text box, table |
| Drawing tools | line, arc group, circle group, rectangle, polygon, Bezier, image, delete |

Left out because KiCad has nothing to put there: Altium's Snap Objects button (KiCad's `magneticSnapToggle` has no icon,
which a toolbar button needs), Quick Routing, Multi-Routing and ActiveRoute, the room tools, Extruded 3D Body and 3D
Body (note 5.10), the pad (the footprint editor places pads), the Cutout polygon (on the Place menu, `P` `Y`, with no
icon of its own) and the Slice polygon, Ordinate and Baseline and Angular dimensions, Toggle Selection and the
select-by-kind entries (`selectNet`, `selectUnconnected` and `selectAll` have no icon), Bring To Front and Send To Back,
and harnesses.

*Panel keys.* Three new `common.` actions, handled by `COMMON_TOOLS` through three methods of `EDA_DRAW_FRAME`, with no
key in stock: `common.Control.showSelectionFilter` (`F12`), `common.Control.toggleAllPanes` (`F4`) and
`common.Control.switchPanelFocus` (`Shift+F5`); they are in the View > Panels menu of both editors. `F11` and
`Shift+F12` were bound by earlier steps. `F4` was Center on Cursor, which the table has on `Home`, and `F12` and
`Shift+F5` were free, so no stock binding is taken from an action that keeps its place. The filter toggles on its own
in the PCB editor; the schematic's pane has no controls of its own (it follows the docked panels), so there the key sets
a flag that keeps it away until the key brings it back. `F4` hides every shown panel (not the toolbars, the canvas or
the message panel) and the next press shows them again; the hide is not remembered across sessions, so a frame closed
with its panels away reopens with them away. `Shift+F5` remembers the panel that had the focus and goes back to it.
`Alt+F5` (View > Full Screen, `common.Control.fullScreen`) switches the window between full screen and its normal size with wxTopLevelWindow::ShowFullScreen, keeping the menu bar and toolbars; it is in the View menu of the schematic, PCB and footprint editors (#217). What Altium hides in full screen was not recorded.

*Default layout.* the former `IsPropertiesDockedRight` helper decides the side of a layout built from scratch: the
Properties pane (and, in the schematic and symbol editors, the selection filter that sits under it) is on the right edge
under the profile and on the left under stock; a configuration that stored a layout is restored over it and keeps its
own. The project panels stay on the left.

*Properties with nothing selected (#216).* Built as a **document mode of `PROPERTIES_PANEL`**, not as registered
properties on `BOARD`: grid, units and snap are settings of the frame, the selection tool and the canvas, not of the
document object, and `PROPERTY_MANAGER` would have needed a copy of each in a second store. A `DOCUMENT_PROPERTY` row
(`common/widgets/document_properties.h`) is a key, a label, a kind (check box, choice, length, text, read-only info)
and a getter and a setter closed over the real setting. With an empty selection `PROPERTIES_PANEL::rebuildProperties`
asks the editor for `documentProperties()`; an editor with none keeps "No objects selected". The rows are built by
`BuildPcbDocumentProperties` (`pcb/widgets/pcb_document_properties.*`, title "Board") and
`BuildSchDocumentProperties` (`sch/widgets/sch_document_properties.*`, title "Document Options"), from a struct of
pointers to the live stores, so a test builds the rows with no window.

*One store.* The Selection Filter rows edit `PCB_SELECTION_TOOL::GetFilter()` (the pane's own store) and then ask the
frame to redraw the pane; the snap rows edit `MAGNETIC_SETTINGS`, `SNAP_INFERENCE_SETTINGS` and the canvas's grid
snapping, the same stores the Preferences snapping page edits (its choice labels are shared); grid, units and grid
origin go through the actions the toolbar and menus run (`gridPreset`, the units actions, `gridSetOrigin`). A setting
changed elsewhere reaches the panel because each idle pass re-reads the rows (`wxEVT_UPDATE_UI`); the board summary
(size, components, layers, nets) is only read when the panel is rebuilt, so a large board is not scanned on idle.

*PCB rows.* Selection Filter (All items and each kind), Snap Options (snap to grid, snapping layers, pads, tracks and
vias, graphics, and the four snap inference options), Board Information (width, height, components, top, bottom, copper
layers, nets: a light read-only summary; the report is #302's), Grid (grid, visible grid, origin X and Y), Other (units,
sheet size, width and height, read-only). *Schematic rows.* Selection Filter, General (units, grid, visible grid, snap
to grid, the four inference options), Page Options (size, width, height, orientation, read-only).

*Left out, no counterpart in KiCad:* Snap Distance and Axis Snap Range, the per-object Snap Objects list (KiCad snaps
by object geometry, pads, tracks and graphics), Guides and the Guide Manager, the Grid Manager's priorities, colors and
component grids (KiCad's grid list is edited in Preferences), Polygon Naming Scheme, Designator Display, Get Size From
Sheet Layer, Board Area and Density, and in the schematic Snap to Electrical Object, Document Font, Sheet Border and
Sheet Color, and the Parameters tab.

<a id="find-similar-history"></a>

### 5.12 Find Similar Objects and the Properties panel with many objects (#244)

`Shift+F` (also `E` `N`) asks for a template object (the status bar says "Choose Template Object") and waits for a
click. The right-click menu's Find Similar Objects takes the object that was clicked, and does not ask. Both editors
use one dialog (`DIALOG_FIND_SIMILAR`) and one matching class (`FIND_SIMILAR`, `include/find_similar.h`).

*Rows.* The rows are the template's properties from `PROPERTY_MANAGER`, the same list the Properties panel shows plus
the object kind, so every property of every kind of object is covered with no list of its own. Each row has the
template's value and a mode: Any (ignored), Same or Different. A candidate with no such property, or one the property
is not available for, is neither Same nor Different, so it fails a row that is not Any.

*Groups.* Kind holds Object Kind alone and is preset to Same. Graphical holds where an object is, how big, which way and
how it is drawn: the properties of KiCad's groups Fill Style, Text Properties, Dimension Properties, Pin Display, Image
Properties, Barcode Properties, Pad Primitives and Technical Layers, and the ungrouped base properties named in
`FIND_SIMILAR::GroupFor` (position, start and end, width, height, orientation, locked, line width, color and the like).
Object Specific holds the rest (layer, net, reference, value, library link, and so on). Space on a selected row steps
it through Any, Same and Different.

*Templates (#265).* Track and Pad have the rows of Altium's capture in its order. A track lists Layer, Net, the solder
mask expansion (Soldermask Margin Override and Soldermask), Start X, Start Y, End X and End Y (X1, Y1, X2, Y2), Width
and Locked. A pad lists Component (its footprint's Reference), Pad Number (Designator), Pad Type, Pin Type, Pad Shape,
Size X and Size Y, Corner Radius Ratio, the hole, Fabrication Property, the mask and paste overrides, the thermal relief
rows, Pad To Die Delay (propagation delay), Position X and Y, Locked (its footprint's) and Orientation (rotation).
Size Y, Corner Radius Ratio and Hole Size Y are listed even where KiCad hides them for the template's own shape. The
rest follow by name. Altium rows with no KiCad property are left out: for a track Keepout, Paste Mask Enabled and
Expansion, Propagation Delay and Selected; for a pad Layer, Hole Size tolerances, the testpoint flags, tenting, Stack
Mode, Plated, Jumper ID, X and Y Offset, Library, Library Template, Linked To Library, Custom Thermal Relief, Hole
Rotation and Selected. An object that has no value for a row takes its footprint's, as a query expression does, so
"Component Same" on a pad selects the pads of that footprint.

*Options.* Zoom Matching, Select Matched, Clear Existing (on), Create Expression and Open Properties (on), and, in the
PCB editor, the Display choice: Normal, Mask or Dim.

*Create Expression.* With it on, Apply and OK write the Same and Different rows as one query expression, in the
language of custom rules and Find by Properties, and select with that expression instead of the rows. The expression is
shown, selectable, under the options, so it can be pasted into a rule. Every Same row is `A.Property == value`, every
Different row `A.Property != value && A.Property != null` (an object without the property is neither), a yes or no is
the property or its negation, an unset optional value is `null`, lengths are in millimeters and angles in degrees
whatever the editor's units, a net is `A.NetName`, and the kind is `A.Type == 'Track'`. The rows are joined by `&&`
in the dialog's order, and no row at all is `true`. The unit tests check that the expression selects exactly what the
rows select, for every row of every kind on a board with tracks, a via, pads and footprints. The language cannot ask
for a property whose name has a hyphen (the post-machining ones); such a row is left out of the expression and the
status line says which.

*Display modes.* Normal draws everything as it was. Mask draws the matches normally and the rest at 5 % of its own
brightness (nearly black); Dim draws the rest at 35 % (faded). Both use the mask a selection memory recall's Mask uses
(`SELECTION_TOOL::DimAllBut()`, painted by `PCB_RENDER_SETTINGS::SetItemMask()`), so there is one mask: the
newest search or recall replaces it. The choice is remembered in the editor's settings
(`find_similar.display_mode`: 0 Normal, 1 Mask, 2 Dim). Cancel after Apply leaves the mask, `Shift+C` (Clear Net
Highlighting, "Clear Filter" in the menu) clears it with the net highlight, and Apply again with Normal or a search that
finds nothing clears it too. With Zoom Matching on, each Apply zooms to the matches again. The schematic editor has no
Create Expression and no mode choice. OK searches, selects, zooms and opens Properties; Apply does the same and leaves
the dialog open, with the count of matches under the options.

*Properties with many objects selected.* The header reads "Footprint / Footprints (and 12 more)" for one kind and "13
objects selected" for a mix. A value that differs shows `*` (it was `<...>`). A per-object identifier (a reference, a pad
number) shows the first object's value, read-only.
<a id="engineering-change-orders-history"></a>

### 5.13 Engineering change orders

Both directions of annotation end in one dialog, Altium's Engineering Change Order, built on `ECO_CHANGE_ORDER`
(`include/eco/eco_change_order.h`), a list of changes that the updaters fill and honor:

- **The list.** The updater (`BOARD_NETLIST_UPDATER` for the schematic to the PCB, `BACK_ANNOTATE` for the PCB to the
  schematic) is run as a dry run with the change order attached and calls `Propose()` for each change it would make:
  a designator, a value, a footprint, an attribute, a field, a net name, a component or a pin added or removed.
  Run for real, in apply mode, `Propose()` answers with the row's Enable state, so the updater makes exactly the
  enabled rows. A row is identified by its kind, object and document.
- **The dialog** (`DIALOG_CHANGE_ORDER`): columns Enable, Action, Affected Object, In/To, Affected Document, Check,
  Done and Message; rows grouped by kind with the count in the header ("Change Component Designators (259)").
  Validate Changes rebuilds the list from the documents as they are and fills Check; Execute Changes applies the
  enabled rows, fills Done and disables itself; Report Changes saves a plain text report; Only Show Errors filters the
  rows. The right-click menu holds Enable All, Disable All, Enable Selected, Disable Selected, Enable or Disable All of
  Same Kind, Invert Selection, Expand All, Collapse All, Cross Probe and Create Report.
- **Unmatched objects.** Altium opens match dialogs for unmatched components and nets, which need a manual pairing the
  updaters do not have. The unmatched footprints and symbols are listed as rows of the group "Unmatched Objects",
  which cannot be enabled.
- **Back annotation** asks first ("N differences, an automatic change order can resolve M. Continue?" with Yes, No and
  Cancel).
- **The log.** Each execution appends a line per change to `<project> SCH ECO <date> <time>.LOG` (back annotation) or
  `<project> PCB ECO <date> <time>.LOG` (forward annotation) in the project folder, in the form
  `Change Component Designator: OldDesignator=C1 NewDesignator=C29`.
- **What the rows do not cover.** Groups, component classes, variants, unit metadata, zone reconnections, unit and pin
  swaps and the removal of nets nothing uses are made with the other changes and are not rows of their own.

<a id="selection-memories-history"></a>

### 5.14 Selection memories (#236)

Altium's eight selection memories, in the PCB and the schematic editors (and the footprint editor's PCB selection tool),
kept by `SELECTION_TOOL` (`include/tool/selection_tool.h`) in a `SELECTION_MEMORY` (`include/selection_memory.h`).

- **Keys.** `Ctrl+1` to `Ctrl+8` store the selection in a memory; `Alt+1` to `Alt+8` recall it as the panel's options say
  (replacing the selection when Clear Existing is on); `Ctrl+Shift+1` to `Ctrl+Shift+8` apply it, which is a recall that
  never clears the selection; `Alt+Shift+1` to `Alt+Shift+8` add it to the selection whatever the options say; `Ctrl+Q`
  shows the Selection Memory panel. Adding the selection to what a memory holds is Shift+click on the panel's Store
  button and has no key: the issue gives `Ctrl+Shift` both to adding to a memory and to applying one, and applying
  keeps the key. They are `common.SelectionMemory.*` actions, one per memory (a hotkey belongs to an action), so the
  table takes the keys in every editor; an editor whose selection tool has no memories does nothing with them.
- **What they take.** `Alt+1`, `Alt+2` and `Alt+4` from the fast grids, `Ctrl+4` from the schematic's Select Connection
  (still in the Select menu) and `Ctrl+Q` from Quit. In the two editors Quit is `Ctrl+Shift+Q`, in the menu and as an
  accelerator (`EDA_BASE_FRAME::initExitKey`). `Alt` plus a digit is also a character on macOS and may be a menu
  mnemonic on some platforms; not checked there.
- **What a memory holds.** The identifiers (`KIID`) of the selected items, not pointers, so an edit does not change a
  memory. A recall resolves them in the document (`BOARD::ResolveItem`, `SCHEMATIC::ResolveItem`), and one that no longer
  exists is dropped from the memory for good. In the schematic an item on another sheet exists but is not selectable
  from this one, so it stays in the memory and is skipped. The memories belong to the document: when the tool is
  asked about another board or root screen than the last it resets them, locks included.
- **The panel** (`DIALOG_SELECTION_MEMORY`, not modal): eight rows of Store, Clear, Apply and Recall with a status
  ("4 Objects", "Memory 2 is empty") and a Lock, which stops the memory being stored into, added to or cleared; the
  options Mask, Select, Zoom and Clear Existing (Select and Clear Existing on to start with); Clear All and Close.
  Mask dims everything that is not in the recalled memory, in the PCB editor by `PCB_RENDER_SETTINGS::SetItemMask` and in
  the schematic by `SCH_RENDER_SETTINGS::m_IsItemMaskActive`; it stays until a recall without Mask, turning the option off, or
  another document.

<a id="measuring-history"></a>

### 5.15 Measuring and Board Information (#302)

Measured from Altium Designer 21.7.2 and built in the PCB editor. The Reports menu is Project Reports (a submenu of the
reports KiCad already had: Board Statistics, Footprint Associations, Footprint Diff, Inspect Constraints, Clearance
Resolution), then Measure Distance, Measure Primitives and Measure Selected Objects, then Board Information. The
capture's order is kept: Bill of Materials (`R` `L`), Project Reports (`R` `R`), Netlist Status (`R` `N`), the three
measuring commands, Board Information.

- **Bill of Materials** (`R` `L`) is the PCB editor's own bill of materials, the Footprint Fields Table on its Export tab
  (`EditorControl.generateBOM`, also under File > Fabrication Outputs): the same grouping, fields and presets, nothing
  copied. It is not a schematic action.
- **Netlist Status** (`R` `N`) opens a report box (Copy and Save, as the other reports): the totals (nets with something
  on them, complete and incomplete nets, connections left to route, the routed length), then one line for each net, `N1:
  2 pads, 0 vias, routed 5mm (F.Cu 5mm), complete`, or `incomplete: 1 connections left, 5mm of airline`. The routed length
  is the length calculator the Net Inspector uses; what is left is the connectivity engine's ratsnest. The board's
  netlist is not compared with a schematic (that is Update PCB from Schematic, with its own report).
  `tools/pcb_netlist_status.{h,cpp}`.

- **Measure Distance** (`Ctrl+M`, `R` `M`; `BOARD_MEASURE_TOOL::MeasureDistance`, which replaces the viewer tools' ruler in
  the PCB editor only). The status bar and the heads-up display say "Select Measure Start Point", then "Select Measure
  End Point"; while the end point moves the display adds `Distance:20.853mm (820.975mil)  Dx:17.272mm (680mil)
  Dy:11.684mm (460mil)`, the current unit first. The second click opens a "Measure Distance" box (Distance, X Distance,
  Y Distance, then "Press Shift+C to clear previous measurements") and the command asks for a start point again, until the
  right button or Esc. The arithmetic and the wording are in `tools/pcb_measure_model.{h,cpp}`, with no window.
- **Measure Primitives** (`R` `P`) asks for "Choose First Primitive" and "Choose Second Primitive" and shows a
  "Clearance" box: `Clearance between Pad R1-1(x,y) on Multi-Layer and Pad ... / 1.12mm (44.094mil)`. The distance is the
  design rule checker's: the two items' effective shapes on one layer (the active one when both are on it), `SHAPE::Collide`
  for the distance and `SHAPE::NearestPoints` for where it is. **Measure Selected Objects** (`R` `S`) does the same for the
  two selected objects. The old `R` `P` (the rules' clearance resolution for two objects) is Project Reports > Clearance
  Resolution.
- **Tags.** A measurement leaves a line with its length and, for a distance, two dimension tags (the X and Y legs of the
  right angle). They are `PCB_MEASURE_TAGS`, a persistent view item on the general-purpose overlay layer, above the selection, and stay until `Shift+C`
  (Clear Net Highlighting also clears them; no second binding) or a new board. Their text is made when they are drawn, so `Q`
  changes it with the rest. The capture's yellow line and cyan dimensions are
  two palette colors three times apart in luminance (`MeasureTagColors`): on a dark canvas the cream ink for the line and
  the grayed text for the dimensions, on a light one the panel color for the line and the grayed text for the dimensions.
  They differ from each other and from the canvas by luminance, never by hue. The amber was dropped from the tags: at
  1.68:1 against the ink it could not make the step, and no palette color is both below amber and 3:1 above the canvas.
- **Board Information** (`R` `B`) opens the Board Report: a checklist, all off to begin with, All On, All Off, "Selected
  objects only", Report and Close. Report is off until something is ticked and shows the report in a box with Copy and
  Save. Items: Board Specifications, Layer Information, Layer Pair (vias by layer span), Copper Area (per copper layer,
  overlaps once), Hole and Slot Sizes, Annular Rings, Pad Mask and Paste Expansions (`tools/pcb_board_report.{h,cpp}`).
  The last four items are built on what the board already knows: Rule Violations is the markers the last Design Rule
  Check run left (errors, warnings and exclusions, then a count for each kind; the selection narrows it to the markers on
  the selected items); Net Lengths is the Netlist Status's length for each net, longest first; Hole to Hole Distances is
  the smallest edge-to-edge spacing of the drilled holes (pad holes and vias, a sweep along X), the rule's minimum and the
  Design Rule Check's too-close and same-place counts; Stackup Thicknesses is each enabled layer of the board's stackup
  with its thickness, the total, and the board thickness setting. Rule Violations and the DRC counts are as of the last
  run: with no markers the report says to run Design Rule Check.
- **`Q`** was already `common.Control.toggleUnits` in every editor; the UI case checks that it changes the heads-up
  display, the status bar and the snap readout together.

<a id="cross-probe-history"></a>

### 5.16 Cross Probe, Cross Select Mode and the Navigation preferences (#301, #224)

Altium Designer 21.7.2's references are in the two issues. What is built, and where it is:

- **Preferences > Common > Navigation** (`PANEL_NAVIGATION_SETTINGS`, `navigation.*` in `kicad_common.json`, one object for
  both editors) is the counterpart of Altium's Preferences > System > Navigation. Highlight Methods: Zooming on, its
  slider at Close (100), and Dimming on, its slider at 80 %. Cross Select Mode: Cross Selection off, and under it Dimming,
  Zooming, Reposition (Ctrl+Shift+Y) and Focus document, all off, and the objects Components, Nets and Pins, all on. The
  options under Cross Selection are gray until it is on. Not built, because Kictium has nothing for them to do:
  Highlight Methods' Selecting, Connective Graph and Include Power Parts, and Objects To Display (the Navigator panel).
- **Autopan** is `input.auto_pan` (on) and `input.auto_pan_speed` (1200 pixels a second, Preferences > Mouse and Touchpad).
  Adaptive: with the pointer a border's width past the canvas edge and beyond it scrolls at the full speed, nearer in at
  that share of it, down to a tenth. The step is the time since the last tick times the speed, so the timer's rate does not
  matter. It replaces KiCad's 1 to 10 acceleration slider.
- **Cross Probe** (`T` `C`, in both editors) takes a click on an object, one after another, until right-click or Esc; the
  status bar asks "Choose Navigation Point" in the schematic editor and "Choose Object To Navigate" in the PCB editor. The
  picked object is sent as a `SyncSelection` of context `SSC_CROSS_PROBE` over the existing KIWAY express mail, and the other
  editor selects it, zooms to it by the Zooming slider (`EDA_DRAW_FRAME::ZoomToNavigationBox`) and dims everything else
  (`SELECTION_TOOL::DimAllBut`, the machinery of a selection memory recall's Mask, at the Dimming slider's level).
  Nothing changes in the editor that started it, and no window is raised. The dim stays until `Shift+C` (Clear Filter, in
  the editor that is dimmed), and the zoom stays after it. A component goes as its footprint or symbol, a pin as its pad, a
  net's object (a wire or label, or a track, via or zone) as every pad or pin on the net, with the connected tracks in the
  PCB editor.
- **Cross Select Mode** (`Shift+Ctrl+X`, `common.Control.crossSelectMode`) is off by default and its Tools menu entry shows
  no check mark in either state. While it is on every selection change is sent as a `SSC_IMPLICIT` sync, filtered by the
  kinds, an empty selection included; the receiver (`PlanSelectionSync`, `include/navigation.h`) selects at once with no
  zoom, no dim and no sheet change unless a sub-option asks. An object on a sheet that is not the one shown clears the
  selection. Reposition (`Ctrl+Shift+Y`, `common.Control.crossSelectReposition`) toggles that option; it centers the other
  editor on the selection without changing the zoom, and Zooming makes it moot. Focus document raises the other editor's
  window if it is showing.
- The old "Select/highlight objects corresponding to ... selection" option of the two editors' Display Options, which
  synchronized the selection always, is gone: Cross Select Mode is that switch now, off by default as in Altium. The
  3D viewer's click still selects in the other editors, as an explicit command.
- **Keys taken:** `Shift+Ctrl+X` was Place Vias in stock KiCad's PCB (and footprint) editor, which Kictium has on `P` `V`.
  `Ctrl+Shift+Y` was free. `T` `C` was Cross Probe to PCB (Schematic) and to Schematic (PCB), the explicit send of the
  selection, which stays in the right-click menu as Select on PCB.
- **Not done:** in Altium an inactive pane's first click only activates it; here the two editors are windows of their own
  and the window system decides what a click on an inactive one does.

<a id="board-shape-history"></a>

### 5.17 Board Shape, origin, grids and Board Planning Mode (#292)

**Board Shape (`D` `S`).** KiCad's board shape is the graphics on Edge.Cuts, so the commands are changes of layer. Define
from Selected Objects (`D` `S` `D`) moves the selected board-level shapes that are closed (rectangle, circle, polygon,
closed Bezier), or that chain into closed outlines (lines and arcs), to Edge.Cuts, unfilled and with the board's edge
width, and removes the shapes that were on Edge.Cuts and are not part of the selection; lines that do not close are
refused with a message and nothing changes. Define Board Cutout (`D` `S` `C`) is the same without the removal: a closed
shape inside the outline is a hole in the board polygon. With nothing selected it starts the polygon tool on Edge.Cuts,
which is Altium's draw-a-cutout. Create Primitives From Board Shape (`D` `S` `P`) copies every Edge.Cuts shape to the
active layer when that is a user layer, and to Dwgs.User otherwise. Each is one undo step. The logic is in
`pcb/tools/pcb_board_shape.cpp`, which a test runs on a constructed board. **Not built, and why:** Create Board Region
from Selected Object and from 3D body (both `D` `S` `R` in Altium), because KiCad's board has no board regions, the rigid
and flex areas of the layer stack that each carry a stack of their own; and Define Board Shape from 3D body
(`D` `S` `B`), because the 2D editor cannot pick a face of a model's solid, and the board shape is not taken from the
footprint a model belongs to (that would be a different command with a different result). Both are in the menu's list of
deliberate omissions.

**Origin (`E` `O` `S`, `E` `O` `R`).** Set Origin was already KiCad's grid origin: one click, a circle-and-cross marker,
Reset needing no prompt. What #292 added: the status bar prompts "Select New Relative Origin" while it waits, and the
click switches the display origin to the grid origin, so the position readout is relative at once (before, it stayed
absolute until the display origin was changed in Preferences). Reset puts the origin at (0, 0), which reads the same as
absolute.

**The `G` list (#292).** The PCB editors' `G` popup (`PCB_GRID_MENU`) offers the frame's grids that Altium's list has, the
seven mil steps (1, 5, 10, 20, 25, 50, 100) and the seven millimeter steps (0.025 to 2.5), each only if the frame's grid
list holds it, then Grid Properties (`Ctrl+G`, the Cartesian Grid Editor below), Grid Overrides (`Shift+Ctrl+G`) and the
Snap Grid X and Snap Grid Y submenus. Altium's Set Global Snap Grid is still KiCad's grid overrides, which are
item-specific grids and not a global value: the capture holds only the name of that item, not the dialog it opens.

**Snap Grid X and Y.** Each submenu lists the fourteen steps, with a check mark on the one the current grid has on that
axis. Choosing one sets that step of the current grid and keeps the other (`SetSnapGridStep`, `pcb_snap_grid.cpp`): the
grid of the frame's list that has the two steps is selected, and when none has them the global snap grid is made (a
grid named `Global Board Snap Grid`, Altium's name for it) or, from then on, rewritten, so that the list does not fill
with grids. A grid is a pair of steps in KiCad too, so X and Y really are separate.

**The Cartesian Grid Editor (`Ctrl+G` in the PCB and footprint editors; the schematic editor's `Ctrl+G` still opens the
grid settings).** A modal dialog, `Cartesian Grid Editor [mil]` (or `[mm]`, the frame's units), with the name
(`Global Board Snap Grid`, grayed), Step X and Step Y (editable lists of the fourteen steps, Step X focused) and a Link
button that keeps Y equal to X and greys it; the display group has the grid's style (dots, lines or small crosses) with
its color swatch, the multiplier (every 2nd, 5th, 10th, 20th or 50th line is a major one, `grid.major_multiplier`, 10
by default as before), Reset to Default (dots, 10x and the theme's color; not the steps), Lighter and Darker (the color
a step brighter or darker); and OK, Cancel and Apply. The color is the theme's grid color, saved as the Appearance panel
saves one. **Not built, and why:** the five links (Set Step X and Step Y in PCB View, from Delta X and Delta Y, and Set
Both Steps from Delta), because the captures hold their names and not what they measure, and each hides the dialog while
a view pick runs; Altium's separate Coarse style and color, because KiCad draws the major lines in the grid's one style
and color and the multiplier is their counterpart; and the Grid Manager and Guide Manager tables of the Properties panel
(overlapping grids with a priority and guide lines), which need a grid model the board does not have. Altium's default
multiplier is 5x; this one keeps KiCad's 10x so the grid does not change for anyone.

**Board Planning Mode (`1`, back with `2`).** The visible layers are saved and replaced by Edge.Cuts, the margin and the
drawing, comment, eco and user layers (`PlanningModeLayers`), which are KiCad's mechanical layers, so the layer tab bar,
which follows the visible layers, shows only those; the active layer becomes Edge.Cuts. A `PCB_PLANNING_ITEM` on the
lowest view layer draws the board polygon as one solid region, and the pads, footprint outlines, tracks and vias as dark
ghosts on it. It redraws when the board changes (`PCB_PLANNING_VIEW` listens to the board). `2` puts the layers and the
active layer back. **Colors are chosen by luminance contrast**, so they read without telling hues apart: the region is a
bright mid green (relative luminance 0.44, contrast 9.7 against the black canvas) and the ghosts a dark gray (0.05, 4.5
against the region), and a unit test holds both ratios. **`2` and routing:** the router's `2` places a via and is a
context action of the router, active only while it runs; the planning keys are `pcb.Control` actions, which act idle.
`3` already shares a key between the 3D viewer and the router the same way. Pressing `2` idle outside planning mode does
nothing, since the 2D layout is what the editor shows.

**The Design menu in planning mode.** Altium's changes to Redefine Board Shape (`D` `R`), Edit Board Shape (`D` `D`),
Move Board Shape (`D` `M`) and Slice Board Region (`D` `L`) (the capture's key list; the issue's wording put Redefine
under `D` `S`). Here the three entries are on the Design menu while planning mode is on (`PlanningModeActive()`), and
`D` `R` is then Redefine and not the rules editor, which comes back with the 2D layout; the menu bar is rebuilt as the
mode starts and ends.

- **Redefine Board Shape** draws a polygon on Edge.Cuts with the polygon tool (clicks for corners, a double click or a
  click on the first corner to close it, `Esc` to give up) and the new polygon replaces every shape on Edge.Cuts, cutouts
  too, in one undo step (`RedefineBoardShape`).
- **Edit Board Shape** selects every shape on Edge.Cuts, so that the point editor shows the corners to drag.
- **Move Board Shape** selects the same and starts the move tool, which carries those shapes and nothing else.

**Not built, and why:** Slice Board Region (`D` `L`) splits a board region of the layer stack in two, and there are no
regions here (see Create Board Region above): slicing the Edge.Cuts outline instead would draw a line across the board
that the board does not know as anything. Altium's Multi-Layer tab is the layer that through pads, vias and holes sit on;
KiCad has no such layer to make active, and in planning mode these objects are already drawn as ghosts on the board.


<a id="footprint-editor-history"></a>

### 5.18 The footprint editor (#303, piece 1)

Altium Designer 21.7.2's PcbLib editor, as captured (issue 303). Built here: its menu bar, the Tools entries KiCad can
do, the PCB Library panel and (piece 2, 5.19) the IPC Compliant Footprint Wizard and its batch generator.

**Menu bar.** `FootprintMenuBar()` (`pcb/interaction/footprint_menus.{h,cpp}`) is a `MENU_DEF` tree like the PCB
editor's, built into the bar by `BuildMenuBar` in `menubar_footprint_editor.cpp` and read by the key-sequence engine
through `FOOTPRINT_EDIT_FRAME::GetKeySequenceSpec`: File (`F`), Edit (`E`), View (`V`), Project (`C`), Place (`P`),
Tools (`T`), Reports (`R`), Window and Help, with no Design, Route or Options menu. The letters are the PCB editor's
wherever the entry is the same (`V` `F`, `V` `D`, `E` `S` ..., `P` `L`, `P` `A` `E`), the roots are the PCB editor's
sequence actions (`P`, `E`, `M`, `S`, `X`, `A`, `V`, `C`, `T`, `R`, `F`), and a test types every row of the table below
into the engine. Altium's Options entries went where its PcbLib editor has them: Preferences, the language and the
plugins are in Tools, the library tables in Project.

| Sequence | Entry | KiCad action |
|---|---|---|
| `P` `P` | Place > Pad | `PadTool.placePad` |
| `P` `K` | Rule Area (Keepout) | `InteractiveDrawing.ruleArea` |
| `P` `L` / `S` / `F` / `R` | Line, Text String, Fill (Rectangle), Solid Region (Polygon) | `line`, `text`, `rectangle`, `graphicPolygon` |
| `P` `A` `A` / `E` / `U`, `P` `D` `L` / `R` / `E` / `C` | Arcs and dimensions | as in the PCB editor |
| `P` `B` | 3D Body... | `ModuleEditor.manage3DBodies` |
| `C` `C` | Project > Compile (Footprint Checker) | `ModuleEditor.checkFootprint` |
| `T` `N` | New Blank Footprint | `ModuleEditor.newFootprint` |
| `T` `W` | Footprint Wizard... | `ModuleEditor.createFootprint` (KiCad's Python wizards) |
| `T` `Z` | IPC Compliant Footprint Wizard... (5.19) | `ModuleEditor.ipcFootprintWizard` |
| `T` `M` | Remove Footprint | `ModuleEditor.deleteFootprint` |
| `T` `R` | Footprint Properties... | `ModuleEditor.footprintProperties` |
| `T` `B` | Manage 3D Bodies for Current Footprint... | `ModuleEditor.manage3DBodies` |
| `T` `U` | Update PCB With Current Footprint | `ModuleEditor.updatePcbFromCurrentFootprint` |
| `T` `A` | Update PCB With All Footprints | `ModuleEditor.updatePcbFromAllFootprints` |
| `T` `P` | Preferences | `openPreferences` |
| `R` `M` | Measure Distance | `measureTool` |

Tools also keeps what KiCad's footprint editor had: Load Footprint from PCB, Insert Footprint into PCB, Cleanup
Graphics, Repair Footprint, and an Edit Objects submenu (Extend and Trim Graphic, Text and Graphics, Mirror, the
Footprint Fields Table, the Pad Table, Enumerate Pads). Reports has Footprint Users and Show Datasheet.

*New actions.* `showPcbLibraryPanel` (View > Panels > PCB Library), `manage3DBodies` (the footprint properties dialog
opened on its 3D Models tab, which holds the models and the extruded bodies; the page the user had is put back when it
closes), `updatePcbFromCurrentFootprint` and `updatePcbFromAllFootprints`. Both Update commands need the board editor
and a saved footprint (they read the library): the first selects the board footprints that use the loaded footprint's
library item and opens Update Footprints from Library on them, the second opens it with nothing selected. `P` `B`
and `T` `B` both land on the 3D Models tab; a body is not created ahead of the dialog.

*In the capture, no KiCad counterpart (listed in `FootprintMenuOmissions()`, with a test).* Manage 3D Bodies for
Library, Extract 3D Models and
3D Body Placement (KiCad edits the 3D models of one footprint); Convert; Add Designators for Assembly Drawing; Clear
Server Links, Library Splitter Wizard and SVN Database Library Maker; Layer Stack Manager and Import Mechanical Layers
(a footprint has no layer stack); `P` `O`, the 3D Model entry (the same tab as `P` `B`).

**PCB Library panel** (`pcb/widgets/panel_pcb_library.{h,cpp}`, its lists in `pcb_library_model.{h,cpp}`). An AUI
pane on the left under the library tree, shown when the editor opens, and in View > Panels. It follows the library of
the footprint the editor works on (the tree's selection, else the loaded footprint). The editor tells it when that may
have changed (the tree's selection, a footprint loaded or reverted, a tab switched or closed, an edit or undo), and
when the library did (the tree synchronized, including a library changed on disk, a footprint deleted or renamed),
which reads the library again. It reads nothing on a timer, as a library on a network or synced drive would be read
again and again, and nothing while hidden. Its buttons are brought up to date as it follows (#719).

- *Mask*: a box, **Apply**, **Clear** and **Magnify**. The mask is case-insensitive, `*` and `?` are wildcards, and a
  mask with none matches anywhere in the name. The mode drop-down is **Normal** (list only the footprints that match) or
  Mask (list them all and gray the others, a difference in lightness only). **Magnify** shows the preview at twice its
  height; Altium's magnifier has no equivalent.
- **Select**, **Zoom** and **Clear Existing** act when a row of Footprint Primitives is chosen: it is selected on the
  canvas, the canvas zooms to it, and the old selection is cleared first (Select and Clear Existing are on by default).
  A footprint that is not the one open is opened first.
- *Footprints*: Name, Pads, Primitives, a row per footprint of the library, drawn as the list scrolls, so a library of
  thousands costs no more than ten. Pads are the pads; primitives are the pads, the drawing items (lines, arcs,
  rectangles, polygons, text, tables, dimensions), the points, the rule areas and the 3D bodies, and not the footprint's
  fields. **Place** puts the footprint in the board editor (it needs one); **Add** starts a new footprint in the library;
  **Delete** removes it from the library after asking; **Edit** opens its properties. Double-click opens it in the
  editor.
- *Footprint Primitives*: Type, Name, X-Size, Y-Size and Layer, in the frame's units. Altium's names: a line is a
  Track, a circle an Arc, a polygon a Region, a rule area a Keepout, a text a String; a pad's name is its number and its
  layer MultiLayer when it is on both outer copper layers. The footprint that is open is listed as it stands, with
  edits not yet saved.
- *Preview*: KiCad's footprint preview (`FOOTPRINT_PREVIEW_WIDGET`), also used by the footprint chooser.

<a id="ipc-footprint-wizard-history"></a>

### 5.19 The IPC Compliant Footprint Wizard (#303, piece 2)

Tools > IPC Compliant Footprint Wizard (`T` `Z`, the mnemonics of the Tools menu being taken: the capture does not say
which letter Altium gives it), `ModuleEditor.ipcFootprintWizard`. Its batch generator is below.

**Pages** (`DIALOG_IPC_FOOTPRINT_WIZARD`, `pcb/dialogs/`): a welcome; *Select Component Type*, a table of Name,
Description and Included Packages with a picture of the family; the dimensions, a minimum and a maximum of each
toleranced value in millimeters beside a picture whose letters say what each one is (chip: L, W, T; small outline: D,
E1, E, L, b, e; quad flat: the same with D1; no-lead: D, E, L, b, e, D2 and E2); the density level (Least, Nominal,
Most, nominal by default), the fabrication and placement tolerances, a courtyard excess of one's own and the
footprint's name; a preview of the land pattern, whose Finish adds the footprint to the library the editor has open,
as New Blank Footprint does. The families are chip (resistors and capacitors, 0201 to 2512, from IPC-SM-782's body
sizes), SOIC/SOP, QFN/DFN with or without an exposed pad, and QFP.

**The model** (`pcb/ipc_land_pattern/ipc_land_pattern.{h,cpp}`, no board and no window): the IPC-7351B solder fillet
model, `Zmax = Lmin + 2 Jt + sqrt( CL^2 + F^2 + P^2 )`, `Gmin = Smax - 2 Jh - sqrt( CS^2 + F^2 + P^2 )`,
`Xmax = Wmin + 2 Js + sqrt( CW^2 + F^2 + P^2 )`, with the inside gap S built from the lead span and the lead length
(S = L - 2 T) and given the root-sum-square tolerance of the standard. The fillet goals and the courtyard excess are
IPC-7351B's tables for the lead style (chip, chip below 0603, gull wing above and below 0.625 mm of pitch, flat
no-lead); Z, G and X are rounded to the grid of the style (0.05 mm, 0.02 mm for chips below 0603). KiCad has no
IPC calculator of its own (the PCB calculator's IPC-2221 is track width), so this is the one copy. The land is
`(Z - G) / 2` long and centered at `(Z + G) / 4`. An exposed pad moves the heel back until it is 0.2 mm from the pad.

**The footprint**: roundrect pads (a quarter of the short side, at most 0.25 mm) on the copper, mask and paste layers; the
exposed pad on copper and mask with its paste split into a grid of paste pads at 65 % coverage; the courtyard, 0.05 mm,
the union of the body and of each side's pads, each with the excess, every corner on a 0.01 mm grid (a chip's on 0.02);
the fabrication outline of the body, 0.1 mm, with a bevel at pin 1; the silkscreen, 0.12 mm, 0.11 mm outside the body and
cut back wherever it would come within 0.2 mm of a pad (0.1 mm on a chip); a dot beside pin 1. The name is the
library's own style (`R_0603_1608Metric`, `SOIC-8_3.9x4.9mm_P1.27mm`, `QFN-32-1EP_5x5mm_P0.5mm_EP3.1x3.1mm`,
`LQFP-48_7x7mm_P0.5mm`), with `_Least` or `_Most` after it at the other levels.

**Checked against the library**: the tests build 15 chips, the SOIC-8, the QFN-32 and the LQFP-48 from the dimensions in
kicad-footprint-generator's data files (for the chips IPC-SM-782's) and compare every pad of the official footprints
(copies in `qa/data/pcb/ipc_land_patterns`, CC-BY-SA with the library exception) in position and size, and the
courtyard's size; the largest difference is 0 mm (measured in internal units, nanometers): every pad, and the nine paste pads of the QFN, is where the library has it. What the generator's
rules gave that this had to match: the rounding is to the style's grid and halves go up (a double holds 2.455 / 0.01 as
245.49999999999997), the root-sum-square tolerance applies to S only, and the gull-wing style changes at 0.625 mm of
pitch. The silkscreen and the pin 1 marker are this code's own and are not compared with the library's.

**The batch generator** (Tools > IPC Compliant Footprints Batch Generator, `T` `H`,
`ModuleEditor.ipcFootprintBatchGenerator`). It makes one footprint per row of a batch file, each as the wizard makes
it, and saves them into the library selected in the Libraries panel. The dialog (`DIALOG_IPC_BATCH_GENERATOR`) lists
what each row makes or why it can't, and Generate saves the rows that can be built. If some names are already in the
library, it asks once whether to replace them or skip them. The reader is `pcb/ipc_land_pattern/ipc_batch.{h,cpp}`
(`ReadIpcBatch()`, no board and no window), and every row goes through the wizard's own `Validate()`.

Altium's own generator reads its spreadsheet templates; their layout isn't in the capture, so Kictium reads a CSV of
its own (decided 2026-12-12; a reader for Altium's templates could sit beside it later, given sample files). The file:

- One footprint per row. The first line that is neither blank nor a comment (`#`) names the columns, separated by
  commas, in any order. Columns the family doesn't use, and columns not listed here, are ignored. A field may be
  quoted (`"QFN-16, no pad"`), with `""` for a quote inside it.
- Numbers are millimeters in the C form (`0.5`), whatever the locale. A toleranced dimension is two columns,
  `<letter>_min` and `<letter>_max`, using the wizard's letters. Column names are matched exactly, since `e` and `E`
  differ; the values of Family, Density, Type and EP are matched in any case.
- A row is left out with a reason if a column it needs is missing, a value isn't a number, a minimum exceeds its
  maximum, the wizard's checks refuse it, or its name is already given by an earlier row.

| Column | Families | Meaning |
|---|---|---|
| `Family` | all, required | `Chip`, `SOIC`, `QFN` or `QFP` |
| `Name` | all | the footprint's name; empty for the one the land pattern generates (`R_0603_1608Metric`, ...) |
| `Density` | all | `Least`, `Nominal` (the default) or `Most` |
| `F`, `P` | all | fabrication and placement tolerances, mm (default 0.1 and 0.05) |
| `Courtyard` | all | a courtyard excess of one's own, mm; empty for IPC-7351B's |
| `Type` | Chip | `R` (the default) or `C` |
| `Imperial`, `Metric` | Chip | the size codes, `0603` and `1608`; required unless `Name` is given |
| `L`, `W`, `T` | Chip | body length, body width, terminal length (`_min`, `_max`) |
| `Package` | SOIC, QFN, QFP | the name's first part (default `SOIC`, `QFN`, `LQFP`) |
| `Pins` | SOIC | pins on each side |
| `PinsAcross`, `PinsDown` | QFN, QFP | pins on the top and bottom edges each, and on the left and right edges each |
| `e` | SOIC, QFN, QFP | pitch |
| `D`, `E1` | SOIC, QFN, QFP | body length and body width (`_min`, `_max`) |
| `E` | SOIC, QFP | lead span across (`_min`, `_max`) |
| `D1` | QFP | lead span down (`_min`, `_max`) |
| `L`, `b` | SOIC, QFN, QFP | lead length and lead width (`_min`, `_max`) |
| `EP`, `D2`, `E2` | QFN | an exposed pad (`yes` or `no`; yes when `D2` or `E2` is given) and its size across and down |

`qa/data/pcb/ipc_batch/sample.csv` is an example. Its first four rows are the wizard's defaults for each family, and
the tests hold the footprints made from them to the wizard's, pad by pad (`IpcBatch`).

<a id="document-tabs-history"></a>

### 5.20 Document tabs, the Stackup tab and the docked 3D view (#443)

Altium opens documents and document-like editors as tabs. Kictium has a strip of tabs inside each editor window, over
upstream's `EDITOR_TABS_PANEL` (which the footprint and symbol editors already use); the schematic and the board stay
in their two windows. The first build has plain tabs: no split, tile, drag-out or reordering.

- **The PCB editor** (T1, #452). The strip is always shown and the Board is its first tab. A tab is a `PCB_DOCUMENT`
  (`pcb/widgets/pcb_document.h`) in a `PCB_DOCUMENT_HOST` (`pcb_document_host.*`), which shows the active document's
  window and hides the others. The Board tab's title and modified mark follow the frame, and closing it closes the
  frame. Ctrl+Tab steps through the documents, most recently used first, and Ctrl+F4 closes the active one. On macOS
  both come from View menu key equivalents (#495), and the physical Control key is meant. Starting a tool raises the
  Board tab, Undo and Redo follow the active document, and F-keys and Ctrl chords typed in a panel still reach the
  tools of what is shown. A tab's right-click menu has Save (which raises that tab and saves the board, as Ctrl+S does
  with it shown) and the four Close items; the upstream editors set no save handler, so their menu is unchanged.
- **The Stackup tab** (T2 and T3, #483 and #484; #247). `D` `K`, and the layer tab menu's Layer Stack Manager, open or
  raise a Stackup tab holding `PANEL_LAYER_STACK_MANAGER` (`pcb/widgets/pcb_document_stackup.*`); the dialog is gone.
  The tab shows the modified mark while it has edits not applied. Apply (under the pages) writes them, and Save with
  the tab shown applies, then saves the board. Closing the tab or the editor with edits asks Apply, Discard or Cancel.
  Shown again after the board's stackup changed under it (in Board Setup), a tab without edits reads the board again
  and one with edits asks Keep My Edits or Reload. See `layer-stack-manager.md`.
- **The docked 3D view** (T4 and T5, #466 and #482; #206, step 13). In the PCB editor `3` swaps the Board tab's content
  for a 3D view and `2` swaps back, keeping the camera; no second window opens. View > 3D Viewer (`V` `W`,
  `show3DViewerWindow`) still opens the separate window. The 3D canvas has its own GL context and holds it only while
  drawing; only the panel is hidden, never the canvas, and on close the 2D canvas is shown before either is torn down.
  A click on a footprint in the docked view selects it in the editor and cross-probes the schematic; a click on empty
  space clears the selection; a part selected in 2D is drawn highlighted in 3D. The docked view keeps its own color
  preset (#478).
- **Schematic sheet tabs** (T6, #460). The schematic editor has a tab for each open sheet, the root sheet first and
  always. Every route into a sheet ends in `SCH_EDIT_FRAME::DisplayCurrentSheet()`, which opens or raises its tab (the
  hierarchy navigator, the navigation actions, entering a sheet symbol, find, ERC and the net navigator). A click on a
  tab changes the sheet through the change-sheet action, so history and the hierarchy panel follow; closing a sheet's
  tab only removes it from the strip, and closing the root sheet's tab closes the schematic, with the usual save prompt
  (#644). Tabs are named by the sheet (by the path when two share a name) and carry the modified mark of the sheet's
  screen. The tab set is a model with no window (`SCH_SHEET_TAB_SET`) with its own tests.
- **Ctrl+`** (#495) opens the layer-preset switcher and cycles it; Ctrl+Tab keeps the documents (and still cycles the
  presets inside the Appearance panel).

Left out, each a backlog issue: split, tile and open in a new window (#643); the schematic's `T` `H`, Up/Down Hierarchy
(#645). The rules editor stays a dialog, as Altium's is modal. The Stackup tab's Apply stays under the pages rather than
on a toolbar row (an open question for the owner).

<a id="symbol-editor-history"></a>

### 5.21 The symbol editor (#303, schematic side)

Altium Designer 21.7.2's SchLib editor, as recorded (issue 303, answers to question 1): File, Edit, View, Project,
Place, Tools, Reports, Window and Help, with Place flat (Pin, the arcs and ellipses, the lines, the polygons and the
texts; IEEE Symbols and Graphic are not built) and a Tools menu of New, Remove, Copy and Move Component, Symbol Wizard,
New and Remove Part, Mode ▸, Find Component, Parameter Manager, Model Manager, Update Schematics, Document Options and
Preferences. Built here (piece 1 and P3): the menu bar, its letters and keys, and the Tools entries KiCad can do;
(piece 2) the SCH Library panel; (piece 3) the origin lines, which KiCad already draws; (piece 4) the Editor pane under
the canvas.

**Menu bar.** `SymbolMenuBar()` (`sch/interaction/symbol_menus.{h,cpp}`) is a `MENU_DEF` tree like the schematic
editor's, built into the bar by `menubar_symbol_editor.cpp` and read by the key-sequence engine through
`SYMBOL_EDIT_FRAME::GetKeySequenceSpec`: File (`F`), Edit (`E`), View (`V`), Project (`C`), Place (`P`), Tools (`T`),
Reports (`R`), Window and Help, and the schematic editor's key-only zoom popup (`Z`). The roots are the schematic
editor's except Align, Jump, Design and Options, which have no menu here. The letters are Altium's, as recorded:
the letter of an entry is the letter after `&` in its label, and a submenu whose key sequence letter is not in its
label says it there (`DeSelect (&X)`, `Panels (&K)`). Entries Altium does not have take letters it leaves over. A test
types every row of the table below into the engine.

- **Place** is flat, in Altium's order and groups: Pin `P`; Arc `A`, Full Circle `U`, Elliptical Arc `I`, Ellipse `E`;
  Line `L`, Rectangle `R`, Round Rectangle `O`; Polygon `Y`, Bezier `B`, Text String `T`, Text Frame `F`; then
  Symbol Anchor `H`, a KiCad extra, not in Altium's recorded list (it moves the symbol's origin). Round Rectangle
  (`drawRoundRectangle`) is the rectangle tool with the corners rounded as it is drawn: 50 mils, or half the shorter
  side while the rectangle is smaller; the radius is then the rectangle's Corner Radius in Properties.
- **Tools**, in the live order: New Component `C`, Symbol Wizard `B`, Remove Component `R`; Copy Component `Y`, Move
  Component `M`; New Part `W`, Remove Part `T`; Mode ▸ `E` (Previous `P`, Next `N`, Rename `R`, Add `A`, Remove `M`, the
  modes); Model Manager `A`, Update Schematics `U`; then KiCad's Derive `V`, Duplicate `L`, Rename `N`, Flatten `F` and
  Add to Schematic `H`; Document Options `D`; the plugins and languages, and Preferences `P`.
- **Edit:** Undo `U`, Redo `R`, Cut `T`, Copy `C`, Copy as Text `E`, Paste `P`; Find Text `F`, Replace Text `A`;
  Select ▸ `S` (Lasso `E`, Inside Area `I`, All `A`); DeSelect ▸ `X` (All On Current Document `A`); Delete `D`,
  Delete Selection `O`, Duplicate `L`; Move ▸ `M`; then KiCad's Pin Table `I`, Symbol Pin Maps `Y`, Update Symbol
  Fields `B` and Bulk Edit Symbol Fields `K`. Align, Jump and Find Similar Objects are not built: the symbol editor has
  no alignment or find-similar tool, and KiCad has no jump to the origin.
- **View:** Fit Document `D`, Fit All Objects `F`, Area `A`, Selected Objects `E`; Zoom In `I`, Zoom Out `O`, Zoom Last
  `Z`, Redraw `R`; Full Screen `S`; Panels ▸ `K`; Symbol Browser `W`; Grids ▸ `G` (Cycle Snap Grid `G`, its reverse
  `R`, Toggle Visible Grid `V`, Set Snap Grid `S`); Toggle Units `U`; Show Hidden Pins `H`; then KiCad's Display ▸ `L`.
  The panel entries moved from `V` `P` to `V` `K`.
- **File:** New Library `N`, Add Library `B`, Close; Save `S`, Save As `A`, Save Copy As `Y`, Save All `L`; Save
  Library As `R`, Revert `V`; Import ▸ `I`, Export ▸ `E`; Edit Library Symbol `D`, Symbol Properties `P`, Compare
  Library with File `M`. Print and Page Setup are hidden in Altium's live menu and are left out. Close is the frame's
  own item (a slot, `Ctrl+W`), so it has no letter in the tree and no key sequence.
- **Project** keeps only the library tables and Configure Paths: Altium's entries work on a project. The symbol
  checker, which was Project > Compile (Symbol Checker), is Reports > Component Rule Check (`R` `R`), where Altium has
  it; Altium's Compile is its project validation, which a library has no counterpart for.
- **Reports:** Component Rule Check `R`; then KiCad's Show Datasheet `D`.

| Sequence | Entry | KiCad action |
|---|---|---|
| `P` `P` | Place > Pin | `SymbolDrawing.placeSymbolPin` |
| `P` `A` / `U` / `I` / `E` | Arc, Full Circle, Elliptical Arc, Ellipse | the symbol editor's drawing actions |
| `P` `L` / `R` / `Y` / `B` | Line, Rectangle, Polygon, Bezier | the symbol editor's drawing actions |
| `P` `O` | Round Rectangle | `drawRoundRectangle` |
| `P` `T` / `F` | Text String, Text Frame | `placeSymbolText`, `drawSymbolTextBox` |
| `P` `H` | Symbol Anchor | `placeSymbolAnchor` |
| `E` `U` / `R` / `T` / `C` / `E` / `P` | Undo, Redo, Cut, Copy, Copy as Text, Paste | the common edit actions |
| `E` `F` / `A` | Find Text, Replace Text | `find`, `findAndReplace` |
| `E` `D` / `O` / `L` | Delete, Delete Selection, Duplicate | `deleteTool`, `delete`, `duplicate` |
| `E` `I` | Pin Table | `InteractiveEdit.pinTable` |
| `M` `M` / `S` / `E` / `L` / `H` / `V` | Move, Move Selection, Rotate Selection, Rotate Selection Clockwise, Mirror | `InteractiveMove.move`, `InteractiveEdit.rotateCCW`, `rotateCW`, `mirrorH`, `mirrorV` |
| `S` `E` / `I` / `A`, `X` `A` | Lasso, Inside Area, All; DeSelect All | `selectSetLasso`, `selectSetRect`, `selectAll`, `unselectAll` |
| `V` `D` / `F` / `A` / `E` | Fit Document, Fit All Objects, Area, Selected Objects | the common zoom actions |
| `V` `I` / `O` / `Z` / `S` / `U` | Zoom In, Zoom Out, Zoom Last, Full Screen, Toggle Units | the common view actions |
| `V` `K` `S` / `E` | Panels > SCH Library, Editor | `showSchLibraryPanel`, `showSymbolModelsPanel` |
| `V` `G` `G` / `R` / `V` / `S` | Grids > Cycle Snap Grid, Reverse, Toggle Visible Grid, Set Snap Grid | `gridNext`, `gridPrev`, `toggleGrid`, `editGrids` |
| `V` `H`, `V` `L` `F` | Show Hidden Pins; Display > Hidden Fields | `showHiddenPins`, `showHiddenFields` |
| `C` `L` | Project > Symbol Libraries | `showSymbolLibTable` |
| `T` `C` | New Component... | `SymbolLibraryControl.newSymbol` |
| `T` `B` | Symbol Wizard... | `showSymbolWizard` |
| `T` `R` | Remove Component | `deleteSymbol` |
| `T` `Y` | Copy Component...: a copy in the library chosen in Destination Library | `copySymbolToLibrary` |
| `T` `M` | Move Component...: the symbol moved to the library chosen in Destination Library | `moveSymbolToLibrary` |
| `T` `W` | New Part | `newSymbolUnit` (new) |
| `T` `T` | Remove Part | `removeSymbolUnit` (new) |
| `T` `E` `P` / `N` | Mode > Previous, Next | `previousBodyStyle`; `InteractiveEdit.toggleDeMorgan` (`cycleBodyStyle`) |
| `T` `E` `R` / `A` / `M` | Mode > Rename, Add, Remove | `renameBodyStyle`, `addBodyStyle`, `removeBodyStyle` |
| `T` `U` | Update Schematics | `updateSchematicsFromSymbol` (new) |
| `T` `V` | Derive Component | `deriveFromExistingSymbol` |
| `T` `P` | Preferences | `openPreferences` |
| `R` `R` | Reports > Component Rule Check | `InspectionTool.checkSymbol` |
| `R` `D` | Show Datasheet | `showDatasheet` |
| `F` `N` / `B` / `S` / `A` / `Y` / `L` / `R` / `V` | New Library, Add Library, Save, Save As, Save Copy As, Save All, Save Library As, Revert | the library and symbol file actions |
| `F` `I` `S`, `F` `E` `S` | Import Symbol, Export Symbol | `importSymbol`, `exportSymbol` |
| `F` `D` / `P` / `M` | Edit Library Symbol, Symbol Properties, Compare Library with File | `editLibSymbolWithLibEdit`, `symbolProperties`, `compareLibraryWithFile` |

Window has the symbol tabs. Nothing the stock bar had is lost, and a test checks it. Save All is disabled for a symbol
opened from the schematic, which the stock bar left out.

*New actions.*

- **New Part** adds an empty unit after the last (`SetUnitCount( n + 1, false )`: Altium's new part holds nothing of the
  others) and shows it.
- **Remove Part** removes the unit shown with what is drawn in it, `LIB_SYMBOL::RemoveUnit`: the units after it move
  down one with their display names, and items common to all units stay. One undo step each. A derived symbol has its
  parent's units, so both refuse it in the info bar; Remove Part refuses the only unit.
- **Update Schematics** is the counterpart of the footprint editor's Update PCB (5.18). It needs the schematic editor
  open and the symbol saved, because the schematic reads the library. It opens the schematic editor's Update Symbols
  from Library (`updateSymbols`, given the `LIB_ID`) with "matching library identifier" chosen and the symbol's
  identifier filled in. A symbol opened from the schematic goes back to it when saved, so the command is disabled for
  it.

**Copy and Move Component** (`T` `Y`, `T` `M`; `SYMBOL_EDIT_FRAME::CopySymbolToLibrary`). Both open Altium's
**Destination Library** dialog (`dialog_destination_library`): a tree with the libraries under "Schematic Library
Documents", columns Document Name and Document Path, and OK disabled until a library is chosen (a double-click on one
is OK too). KiCad has no open library documents, so the tree lists every library that can be written, but the
symbol's own, which Duplicate Component covers (`DestinationLibraries`).

- *Copy* puts the symbol in the library chosen under its own name, with its parents for a derived symbol, as Save Copy
  As does; names already there are overwritten or renamed, as the user answers. The library is left to be saved.
- *Move* asks first, naming the component and both libraries (`MoveComponentPrompt`), then copies it, saves the
  destination, and only then removes the symbol from its source, which is left to be saved; the editor goes on with
  the symbol in its new library. If the destination cannot be saved, the symbol stays in its source too. A symbol
  others in its library derive from, or one in a library that cannot be changed, is not moved, with the reason.
  Altium's recording could not show whether Move removes the source (one library was open), so this is KiCad's
  choice.
- File > Save Copy As stays KiCad's dialog, which also renames.

**Model Manager** (`T` `A`, `showModelManager`; `dialog_model_manager`), as recorded (question 4): a dialog titled
Model Manager with, at the left, a Mask (starting as `*`, matched as the SCH Library panel's mask is) and the library's
symbols in columns Component and Description; at the right the chosen symbol's models, Add Footprint ▾, Remove and
Edit..., and the preview under them; Close at the bottom (Esc too). The right side is the Editor pane's panel
(`PANEL_SYMBOL_MODELS`, with its preview placed under the list), so it lists, adds, removes and previews as the pane
does. Choosing a symbol opens it in the editor, as the models shown and edited are those of the symbol on the canvas;
the dialog follows the editor through the frame's panel follow (`AddPanelsFollower`), so an edit, an undo or a symbol
added shows in it. The symbol is opened once the list's selection event is done, as its follow rebuilds the list, and
a follow that leaves the rows as they were only moves the choice. A mask that hides the symbol on the canvas leaves the
list with nothing chosen and the right side on that symbol, the canvas's. Not confirmed in Altium: whether choosing a
symbol there opens it in the editor, and what its right side shows when the mask hides the chosen symbol.

**Library Options** (`T` `D`, `showLibraryOptions`). Altium's Document Options opens no dialog: it shows the
Properties panel in its Library Options mode (question 5). Built on the Properties panel's document mode (5.11, #216):
`SYMBOL_EDIT_FRAME::ShowLibraryOptions` clears the selection and has the panel, titled Library Options, show the
schematic editor's document rows without the page (Selection Filter; General: Units, Grid, Visible grid, Snap to
grid and the snap inference options), and two rows of the symbol editor's View menu, Show hidden pins and Show hidden
fields, which run that menu's actions (`BuildSchDocumentProperties`, `SHOW_HIDDEN_PINS`, `SHOW_HIDDEN_FIELDS`). They
show until something is selected or another symbol is opened; with nothing selected after that, the panel shows the
symbol, as KiCad's does. KiCad's panel has its own search box above the rows.

- *Left out, no counterpart in the symbol editor:* Sheet Border and Sheet Color (a symbol has no sheet), and Show
  Comment/Designator (Altium's Comment and Designator are KiCad's Value and Reference fields, shown or hidden each on
  its own; Show hidden fields shows the hidden ones).

**Modes** (Tools > Mode ▸, piece P4). Altium's modes are KiCad's body styles, as recorded (question 2): Previous,
Next and Rename, disabled while the symbol has only Normal; Add and Remove; then the modes, Normal first and each added
one after it, the one shown checked.

- *The list* is built each time the submenu opens (`SYMBOL_MENU_SLOT::MODES`, `ACTION_MENU::SetDynamicList`, a
  general list of check entries for a menu bar's submenu); choosing a mode shows it (`selectBodyStyle`). A symbol with
  one body style lists Normal alone.
- *Add* (`addBodyStyle`, `LIB_SYMBOL::AddBodyStyle`) names a symbol's first body style Normal and the new one Mode 1,
  Mode 2 and on, shows it, and starts it as a copy of the first body style's own drawings and pins (items common to
  every body style stay common). De Morgan's Standard and Alternate keep their names and become named body styles.
- *Remove* (`removeBodyStyle`, `LIB_SYMBOL::RemoveBodyStyle`) removes the mode shown and what is drawn in it; the modes
  after it move down. Normal cannot be removed; a symbol left with one has no names. It does not ask, as Undo brings it
  back.
- *Rename* (`renameBodyStyle`) asks for the shown mode's new name.
- A derived symbol has the modes of its root: Add, Remove and Rename are disabled for it, with the reason in the info
  bar if run from a key.
- Not confirmed in Altium: what an added mode is called and what it starts with, and whether Remove asks.

**Symbol Wizard** (`T` `B`, `showSymbolWizard`; `dialog_symbol_wizard`, its model `symbol_wizard_model`), as
recorded (question 3):

- *The top row:* Number of Pins (starting at 4), Layout Style (Dual in-line, Quad side, Connector zig-zag, Connector,
  Single in-line, Manual) and the hint "Smart Paste: Ctrl+Shift+V". The layouts put the pins on the body's sides: Dual
  in-line the first half down the left and the rest up the right; Quad side counterclockwise from the top left;
  Connector zig-zag odd pins left and even right; Connector all left; Single in-line all along the bottom; Manual each
  row's own side. A side chosen in the grid switches the layout to Manual.
- *The pin grid:* Position, Group, Display Name, Designator, Electrical Type (KiCad's types, with their icons),
  Description and Side. Four pins start as Altium's did: 1 to 4, Input, Left, Left, Right, Right; more pins are
  numbered on from the last. Group and Description are kept in the wizard only: a KiCad pin has neither.
- *Smart Paste* (Ctrl+Shift+V) takes rows copied from a spreadsheet as the pins: a first row of column names says which
  column is which, else the grid's order after Position; Altium's type names (IO, HiZ, Power...) are read too. Sides in
  the text make the layout Manual.
- *The preview* at the right shows the symbol the pins make: each pin 100 mils long and apart, round the body as an
  IC's pins are numbered, a rectangle sized to hold them, every pin end on the 100 mil grid.
- *Place* places the pins and body into the symbol shown, in the unit shown (one undo step); its menu adds Place New
  Symbol (a new symbol in the library, named Component_1 or the next free number, as Altium names a new component)
  and Place New Part (a new unit holding them). Continue editing after placement keeps the wizard open.
- *Cancel* (or Esc) asks "Do you want to place the changes?": Yes places as Place does, No closes, Cancel stays.
- *Left out or KiCad's way:* the Layout Style drop-down shows names, not Altium's pictures; the grid does not group its
  rows under "Group: (n items)"; the preview fits the symbol and has no zoom slider. Not confirmed in Altium: where
  Place Symbol puts the pins in a symbol that has some, the pin length and spacing, and the confirmation's title.

*In Altium's menus, not built (listed in `SymbolMenuOmissions()`, with a reason and a test).*

- No KiCad counterpart: Place > IEEE Symbols (KiCad has pin shapes but no IEEE graphic primitives); Graphic (a symbol
  holds no images: the symbol library format has no image item); Find Component,
  Parameter Manager, XSpice Model Wizard, Update Parameters From Database, Generate SimModel Files, Clear Server Links,
  Library Splitter Wizard, SVN Database Library Maker and Configure Pin Swapping; Paste Array; Outside Area, Touching
  Rectangle, Touching Line and Toggle Selection; the other DeSelect entries; Move Selection by X, Y and the stacking
  entries; Around Point; Status Bar and Command Status; Toolbars; Component, Library List and Library Report.
- Not built because the symbol editor lacks the tool: Align, Jump (Origin, New Location) and Find Similar Objects.
- Find Next: Altium's letter `X` is DeSelect's key sequence letter here; `F3` finds the next.

*Unconfirmed in Altium, KiCad's behavior kept.* The recording did not settle these:

- Create Report's format;
- whether Move Component removes the source (here it does, only once the copy is saved; see Copy and Move Component);
- Update All's menu;
- which wins when two libraries hold the same footprint name;
- whether locked primitives are kept.

*Deliberate difference.* Place with no schematic open: with a project loaded, the project's root sheet opens and
placement starts; a new untitled schematic only when no project is loaded.

**SCH Library panel** (piece 2: `sch/widgets/panel_sch_library.{h,cpp}`, its list in `sch_library_model.{h,cpp}`).

- *Where it is.* An AUI pane in the left column under the library tree, shown when the editor opens, and in
  View > Panels (`V` `K` `S`, `showSchLibraryPanel`).
- *What it lists.* The symbols of the library of the symbol being worked on (the tree's selection, else the symbol on
  the canvas), from the library manager, so new symbols and edits not yet saved are listed. Its columns are Design
  Item ID (the symbol's name) and Description (on one line). Rows start in the library tree's order: numbers in names
  compare as numbers and case is ignored.
- *The mask box* across the top, as Altium's (question 9), lists only the symbols whose names match: an empty box or
  `*` lists them all, a mask with `*` or `?` is a wildcard pattern for the whole name, and any other text is looked for
  anywhere in the name, case ignored (`SchLibraryRowMatchesMask`). A mask entered with Return goes into the box's
  drop-down, the last ten kept. Its **...** button lists every symbol again. Not confirmed in Altium, KiCad's way kept:
  what Altium's mask matches beyond the name, and what its "..." button does (only that it is there was recorded).
- *Sorting.* A click on a column's header sorts by it, again turns the order round; the header shows the arrow, and
  Design Item ID ascending is the order the panel opens in (`SortSchLibraryRows`). Rows with the same text stay in
  Design Item ID order.
- *Keeping up.* The editor tells it when something it shows may have changed: the tree's selection, a symbol loaded,
  an edit, the libraries synced (which includes a library changed on disk), and a symbol deleted, renamed or reverted.
  It then follows another library, a change in the library's hash (a symbol added, deleted, renamed or described anew)
  or another symbol, and reads nothing on a timer, as a library on a network or synced drive would be read again and
  again. Its buttons are brought up to date as it follows. The list is drawn as it scrolls.
- *The buttons.*
  - **Place** puts the symbol into the schematic editor (Add Symbol to Schematic), in the unit and body style shown.
    With no schematic editor open it opens one first, as Altium made and opened `Sheet1.SchDoc`: on the project's root
    sheet, made if it does not exist, or with no project loaded on a new untitled schematic
    (`SchLibraryPlaceSchematic`).
  - **Add** starts a new symbol in the library.
  - **Delete** asks in Altium's "Confirm" box, "Delete component [name] from library library?" with Yes and No, then
    removes the symbol with the editor's Delete Symbol, which leaves the library unsaved until it is saved.
  - **Edit** opens Symbol Properties.
  - Choosing a row selects the symbol in the library tree; a double-click opens it and shows it in the Properties
    panel, as Altium's opens its Properties panel on the component (KiCad's panel shows the symbol when nothing on
    the canvas is selected, so the selection is cleared).

**Origin lines** (piece 3). Altium's SchLib editor draws the origin as two thin lines across the whole canvas, and so
does KiCad's symbol editor, so nothing was built:

- The frame turns the graphics layer's axes on and keeps them on (its constructor, `SwitchCanvas` and both settings
  functions), in the color of `LAYER_SCHEMATIC_GRID_AXES`.
- The grid shader draws them through world x = 0 and y = 0 at every pixel of the canvas, one minor grid line wide.
  Cairo's `drawAxes` runs them from corner to corner.
- They show whether or not the grid does.
- Question 11 asks whether Altium has a View option for them; until then they are always on, and their color is the
  axes color in the color theme.

**Editor pane** (piece 4: `sch/widgets/panel_symbol_models.{h,cpp}`, its list in `symbol_model_list.{h,cpp}`). An AUI
pane under the canvas, captioned Editor as in Altium, shown when the editor opens, and in View > Panels (`V` `K` `E`,
`showSymbolModelsPanel`).

- *What it lists.* The models the symbol on the canvas carries, in columns Model, Type, Location and Description:
  - its footprint (the Footprint field): Model is the footprint's name, Type is Footprint, Location its library;
  - its simulation model (the Sim fields): Model is the model's name, or its device and type for a built-in model,
    Type is Simulation, Location the model's library file or Built-in, Description the device and type.
  Footprint filters narrow the footprint chooser and are not listed. A model the simulator would infer from the
  reference and value is not one the symbol carries, and is not listed either.
- *One footprint.* Altium's symbol can carry several footprint models with one marked current; a KiCad symbol carries
  one. Add Footprint on a symbol that has one opens the chooser at it, and what is chosen takes its place.
- *The preview*, at the pane's right end, shows the footprint in 3D as Altium opens it, with a toggle above it that
  names the view it switches to ("2D" in 3D, "3D" in 2D, so its state reads without telling a pressed shade from a
  raised one) (`FOOTPRINT_3D_PREVIEW_PANEL_BASE`, the footprint chooser's 3D canvas made through the PCB KIFACE; the 2D
  view is KiCad's footprint preview). Each view is made when there is first a footprint to show in it. On a machine
  where no 3D view can be made, the 2D one is shown and the toggle is disabled, its tooltip saying why. The 2D view is
  fitted to the footprint's texts as well as its body, as the pane is too short for the reference and value to fall
  inside the usual margin. With no footprint it says "There is no preview available" (Altium's words); with a footprint
  not named with its library, or one that cannot be read, it says that. The preview loads the footprint's own library
  when it is not loaded yet (one library, not the whole table: nothing in the symbol editor starts the background load,
  and the preview needs only the one). Each view takes the whole preview area; the 3D view starts each footprint from
  its first view. Measured under Xvfb (llvmpipe, 2026-12-15): switching symbols costs about 44 ms more in 3D than in 2D,
  more the first time a model's STEP file is read.
- *The buttons.*
  - **Add Footprint** opens KiCad's footprint chooser, told the symbol's pins and footprint filters as the properties
    panel tells it. Its arrow offers Footprint... and Simulation Model..., which opens the simulation model dialog.
  - **Remove** takes the chosen model away (the Footprint field emptied, or every Sim field removed), one undo step; it
    does not ask, as Undo brings it back.
  - **Edit...** opens the chosen model's chooser or dialog; a double-click on a row does the same.
  - The buttons are disabled for a symbol that cannot be edited; Remove and Edit need a row chosen.
- *Keeping up.* It follows the symbol on the canvas through the same request as the SCH Library panel
  (`RequestPanelsFollow`), so every edit, undo and symbol loaded shows in it, with no timer.
- *Hooks for question 10.* Not built until Altium's answers come:
  - Add Footprint's other entries (Altium's arrow also lists model kinds KiCad has no counterpart for);
  - the footprint's description in Description (KiCad would read the footprint library to get it);
  - what Location shows in Altium, and whether Remove asks.

<a id="update-from-pcb-libraries-history"></a>

### 5.22 Update From PCB Libraries (#303, PCB side)

Altium's Tools > Update From PCB Libraries (`T` `L`), recorded in Altium Designer 21.7.2 (#303, answers to questions
12 to 17). KiCad's Update Footprints from Library stays as it was, with its own Tools entry (`T` `Y`); Multi-Channel,
whose letter was L, is now `T` `B`.

- **The comparison** (`pcb/footprint_library_diff.{h,cpp}`): a board footprint against the library footprint of the same
  library and name, primitive by primitive. Pads, graphics and rule areas of either copy with no equal in the other are
  listed, a moved one twice ("PCB: ..." and "Library: ..."), with its layers and whether it is drilled. The library copy
  is placed, turned and flipped as the board's; the comparisons are the library parity check's. Texts are not
  compared: a designator moved on the board stays the board's, as Altium kept it.
- **Options** (`dialog_update_from_pcb_libraries_options`): Layers To Include, the board's used layers (those its
  footprints, drawings, tracks and zones are on; `UsedBoardLayers`) then Pad Holes and Via Holes with their colors, all
  ticked, as Altium lists them; a layer only a library footprint uses is not listed and is compared; Include All with
  its menu (Include All, Include None, Include Selected, Don't Include Selected); Update All Footprints, which updates
  every component that differs without the comparison.
- **The comparison window** (`dialog_update_from_pcb_libraries`): the parts list (Selected, Designator, Footprint,
  Library Footprint, Path shortened as Altium shortens it, Match, Update ticked for a mismatch) under its count; Update
  All with Update None under its arrow; Difference Details for the chosen component, a tab for all layers and one per
  layer that differs with its count, then Pad Holes; the differing primitives (Object Type, Identifier, Detail) beside
  both copies laid over each other, the differing areas lit as grid cells as fine as Highlight Cell Density sets.
- **Accept Changes (Create ECO)** and **Update All Footprints (Create ECO)** open the Engineering Change Order with a
  "Change Physical Footprints" group, one Modify row per ticked component in the board's document. Execute Changes
  first asks the Component(s) Update Options, "Primitives / Attributes to Update", every box ticked: Text On Any Layer;
  Other On SilkScreen, Mechanical (fabrication, courtyards, user and drawing layers) and Other Layers (copper, masks,
  paste, the edge); Pad(s) Attributes Solder Mask Expansion, Paste Mask Expansion, Thermal Relief Overrides. Cancel
  there leaves the order unexecuted. Pads and 3D models always come from the library; an unticked graphic class keeps
  the board's graphics, an unticked pad attribute the board pad's value; texts keep their positions whatever is ticked,
  as Altium kept a moved designator (`pcb/update_from_libraries_apply.{h,cpp}`). In Altium the comparison window stays
  open behind the change order and closes with it; here it closes as the change order opens.
- **A footprint that cannot be read** is a mismatch listing every primitive of the board's copy, as Altium showed a
  component whose library file was gone.
- **Not confirmed in Altium, KiCad's way kept:** Create Report writes a plain text report (Altium's is HTML from a
  template that was not installed where it was recorded); Update All's menu (it could not be opened); which wins when
  two libraries hold the same footprint name (here the footprint's own library and name decide); whether locked
  primitives and the comment's position are kept (here texts are kept).

<a id="mapping-tables-history"></a>

## 6. Mapping tables

"=" means the KiCad action exists and only its binding or menu place changes. "new" needs code, described in
section 5. "-" is deliberately left out. A name with dots is the action's registered name, with the `eeschema.` or
`pcbnew.` prefix dropped where the table is for one editor; a bare identifier (`zoomIn`, `gridNext`) is the C++
member of `ACTIONS`, `SCH_ACTIONS` or `PCB_ACTIONS`, whose registered name is in its definition and sometimes
differs (`ACTIONS::gridProperties` is `common.Control.editGrids`). The profile's hotkey table uses registered names.

<a id="schematic-sequences"></a>

### 6.1 Schematic sequences

| Sequence | Altium command | KiCad action | |
|---|---|---|---|
| `P` `P` | Place Part | `InteractiveDrawing.placeSymbol` | = |
| `P` `W` (also `Ctrl+W`) | Place Wire | `InteractiveDrawingLineWireBus.drawWires` | = |
| `P` `B` | Place Bus | `InteractiveDrawingLineWireBus.drawBuses` | = |
| `P` `U` | Bus Entry | `InteractiveDrawing.placeBusWireEntry` | = |
| `P` `N` | Net Label | `InteractiveDrawing.placeLabel` | = (behavior: 5.9) |
| `P` `O` | Power Port | `InteractiveDrawing.placePowerSymbol` | = |
| `P` `R` | Port | `InteractiveDrawing.placeHierarchicalLabel` | = |
| `P` `C` | Off Sheet Connector | `InteractiveDrawing.placeGlobalLabel` | = |
| `P` `S` | Sheet Symbol | `InteractiveDrawing.drawSheet` | = |
| `P` `E` | Sheet Entry | `InteractiveDrawing.placeSheetPin` | = |
| `P` `J` | Junction (older Altium) | `InteractiveDrawing.placeJunction` | = |
| `P` `V` `N` | Directives > Generic No ERC | `InteractiveDrawing.placeNoConnect` | = |
| `P` `V` `M` | Directives > Parameter Set | `InteractiveDrawing.placeClassLabel` | = |
| `P` `V` `L` | Directives > Blanket | `InteractiveDrawing.drawRuleArea` | = |
| `P` `T` | Text String | `InteractiveDrawing.placeSchematicText` | = |
| `P` `F` | Text Frame | `InteractiveDrawing.drawTextBox` | = |
| `P` `D` `L` / `R` / `A` / `U` / `E` / `Y` / `B` / `G` | Drawing Tools: line, rectangle, arc, full circle, ellipse, polygon, Bezier, graphic | `drawLines`, `drawRectangle`, `drawArc`, `drawCircle`, `drawEllipse`, `drawPolygon`, `drawBezier`, `placeImage` | = |
| `E` `D` | Delete (pick objects) | `common.Interactive.deleteTool` | = |
| `E` `W` | Break Wire | `InteractiveEdit.breakWire` | = |
| `E` `N` (also `Shift+F`) | Find Similar Objects | `EditorControl.findSimilar` (and `findSimilarFromSelection`, from the right-click menu) | new (#244) |
| `M` `M` / `M` `S` | Move / Move Selection | `InteractiveMove.move` | = |
| `M` `D` / `M` `R` | Drag / Drag Selection | `InteractiveMove.drag` | = |
| `M` `E` / `M` `L` | Rotate Selection / clockwise | `InteractiveEdit.rotateCCW` / `rotateCW` | = |
| `S` `A` (also `Ctrl+A`) | Select All | `common.Interactive.selectAll` | = |
| `S` `C` | Select Connection | `InteractiveSelection.SelectConnection` | = |
| `S` `I` / `S` `E` | Inside Area / Lasso | `common.Interactive.selectSetRect` / `selectSetLasso` | = |
| `X` `A` | DeSelect All | `common.Interactive.unselectAll` | = |
| `A` `L` / `R` / `T` / `B` / `C` / `V` / `G` | Align left, right, top, bottom, horizontal centers, vertical centers, to grid | `Align.alignLeft` … `alignCenterX`, `alignCenterY`, `AlignToGrid` | = |
| `J` `C` | Jump to Component | `common.Interactive.find` | = |
| `V` `D` | Fit Document | `common.Control.zoomFitScreen` | = |
| `V` `F` (also `Ctrl+PgDn`) | Fit All Objects | `common.Control.zoomFitObjects` | = |
| `V` `A` | Zoom Area | `common.Control.zoomTool` | = |
| `V` `E` | Selected Objects | `common.Control.zoomFitSelection` | = |
| `V` `I` / `V` `O` | Zoom In / Out | `common.Control.zoomIn` / `zoomOut` | = |
| `V` `Z` | Zoom Last | `common.Control.undoZoom` | = |
| `V` `G` `G` / `R` / `V` / `S` | Grids: cycle, reverse, toggle visible, set | `gridNext`, `gridPrev`, `toggleGrid`, `gridProperties` | = |
| `V` `U` | Toggle Units | `common.Control.toggleUnits` | = |
| `V` `S` (also `Alt+F5`) | Full Screen | `common.Control.fullScreen` | new (#217) |
| `Z` … | Zoom popup: `W` window, `I`, `O`, `E` selected, `L` last, `A` all, `S` sheet | as the `V` rows | = |
| `C` `C` | Project > Compile | `InspectionTool.runERC` | = |
| `C` `O` | Project Options | `EditorControl.schematicSetup` | = |
| `D` `U` | Update PCB Document: forward annotation, shown as an Engineering Change Order (5.13) | `common.Control.updatePcbFromSchematic` | = |
| `D` `B` | Browse Library | Symbol Library Browser | = |
| `D` `N` | Netlist | `EditorControl.exportNetlist` | = |
| `T` `A` `A` | Annotate Schematics | `EditorControl.annotate` | = |
| `T` `A` `U` | Annotate Schematics Quietly | `EditorControl.annotateQuietly` | new (silent, with the Annotate dialog's last options) |
| `T` `A` `R` | Reset Schematic Designators | `EditorControl.resetAnnotation` | new |
| `T` `A` `D` | Reset Duplicate Schematic Designators | `EditorControl.resetDuplicateAnnotation` | new |
| `T` `G` | Footprint Manager | `EditorControl.assignFootprints` | = |
| `T` `R` | Parameter Manager | `EditorControl.editSymbolFields` | = |
| `T` `L` | Update From Libraries | `InteractiveEdit.updateSymbols` | = |
| `T` `H` | Up/Down Hierarchy | `NavigateTool.enterSheet` on a sheet, else `leaveSheet` | new (one small action) |
| `T` `C` | Cross Probe | `EditorControl.crossProbe` | new (5.16) |
| `T` `D` | Cross Select Mode (`Shift+Ctrl+X`) | `common.Control.crossSelectMode` | new (5.16) |
| `T` `P` | Preferences | `common.SuiteControl.openPreferences` | = |
| `R` `I` | Bill of Materials | `EditorControl.generateBOM` | = |
| `R` `M` (also `Ctrl+M`) | Measure Distance | `common.Interactive.measureTool` | = |
| `O` `D` / `O` `S` | Document Options / Sheet | Page Settings | = |
| `O` `P` | Preferences | `openPreferences` | = |
| `O` `G` | Grids | `common.Control.editGrids` | = |
| `F` `S` / `F` `A` / `F` `P` / `F` `O` | Save, Save As, Print, Open | the common file actions | = |

<a id="schematic-keys"></a>

### 6.2 Schematic direct and in-command keys

| Key | Where | Function | KiCad action | |
|---|---|---|---|---|
| `Space` / `Shift+Space` | idle with selection, placing, moving | rotate CCW / CW | `InteractiveEdit.rotateCCW` / `rotateCW` (context aliases in the loops) | = |
| `Space` | drawing a wire, bus or line | flip corner | `InteractiveDrawingLineWireBus.switchPosture` | = |
| `Shift+Space` | drawing a wire | cycle 90 / 45 / any angle | `EditorControl.lineModeNext` | = (same key) |
| `X` / `Y` | selection, placing, moving | flip | `InteractiveEdit.mirrorH` / `mirrorV` | = (same keys) |
| `Tab` | placing, moving | properties of the item on the cursor | `InteractiveEdit.properties` | = |
| `Backspace` | wiring | remove last vertex | `undoLastSegment` | = (same key) |
| `Enter` | any | left click | `common.Control.cursorClick` | = (same key) |
| right-click, `Esc` | any command | back out one level | `cancelInteractive` | new (5.5) |
| `Shift+F1`, `` ` `` | any command | list this command's keys | new action (5.5) | new |
| `PgUp` / `PgDn` | any | zoom in / out at the cursor | `zoomIn` / `zoomOut` | = |
| `Home` | any | center on the cursor | `common.Control.zoomCenter` | = |
| `End` | any | redraw | `common.Control.zoomRedraw` | = |
| `Ctrl+PgDn` | any | fit all objects | `zoomFitObjects` | = |
| `G` / `Shift+G` | any | next / previous snap grid | `gridNext` / `gridPrev` | = |
| `Ctrl+Shift+G` | idle | toggle visible grid | `toggleGrid` | = |
| arrows / `Shift`+arrows | any | cursor one step / ten steps | `cursorUp` … / `cursorUpFast` … | = |
| `Ctrl`+arrows | selection | nudge selection one grid step (`Shift` for ten) | new nudge actions | new |
| `Ctrl+R` | selection | rubber stamp | `common.Interactive.duplicate` | = |
| `Ctrl+M` | idle | measure | `measureTool` | = |
| `Shift+C` | idle | clear filter and highlight | `EditorControl.clearHighlight` | = |
| `Insert` | idle | repeat last item | `repeatDrawItem` | = (same key) |
| `F2` | field or label selected | edit in place | new (5.9) | new |
| `F11` | any | Properties panel | `common.Control.showProperties` | = |
| `Ctrl`+drag | on an object | the other of move and drag | new (5.9) | new |
| double-click | on an object | properties | unchanged | = |
| `Delete` | selection | delete | unchanged | = |

Keys KiCad uses that the profile frees: `A`, `P`, `W`, `B`, `L`, `H`, `S`, `T`, `J`, `Q`, `Z`, `C`, `I`, `M`, `G`,
`E`, `U`, `V`, `F`, `O`, `R`, `D`, `N`. `V`, `U` and `F` (edit value, reference, footprint) have no Altium key;
they stay reachable from the right-click "Edit Main Fields" submenu, by double-clicking the field, and by `F2`.

<a id="pcb-sequences"></a>

### 6.3 PCB sequences

| Sequence | Altium command | KiCad action | |
|---|---|---|---|
| `P` `T` (also `Ctrl+W`) | Place Track / Interactive Routing | `InteractiveRouter.SingleTrack` | = |
| `U` `T` | Route > Interactive Routing | `InteractiveRouter.SingleTrack` | = |
| `U` `I` | Interactive Differential Pair Routing | `InteractiveRouter.DiffPair` | = |
| `U` `R` / `U` `P` | Interactive Length Tuning / diff pair | `LengthTuner.TuneSingleTrack` / `TuneDiffPair` | = |
| `U` `L` | Gloss Selected | `InteractiveRouter.OptimizeSelected` | = |
| `U` `C` | Retrace Selected | `InteractiveRouter.RetraceSelected` | new (#522); Altium's letter, checked on screen; Kictium's Spread Tracks, which Altium lacks, moves to `U` `S` |
| `U` `U` `A` | Un-Route All | `GlobalEdit.globalDeletions` | = (dialog) |
| `U` `U` `N` / `C` / `O` | Un-Route net, connection, component | `SelectNet` or `SelectConnection`, then `unrouteSelected` | new (three small composite actions) |
| `P` `V` | Via | `InteractiveDrawing.via` | = |
| `P` `C` | Component | `EditorControl.placeFootprint` | = |
| `P` `G` | Polygon Pour | `InteractiveDrawing.zone` | = |
| `P` `Y` | Polygon Pour Cutout: a rule area that keeps copper pours out, a dashed outline with no fill (#298) | `InteractiveDrawing.pourCutout` | new |
| `P` `K` … | Keepout | `InteractiveDrawing.ruleArea` | = |
| `P` `L` | Line | `InteractiveDrawing.line` | = |
| `P` `S` | String | `InteractiveDrawing.text` | = |
| `P` `F` / `P` `E` | Fill / Rectangle | `InteractiveDrawing.rectangle` | = |
| `P` `R` | Solid Region | `InteractiveDrawing.graphicPolygon` | = |
| `P` `A` `A` / `E` / `U` | Arc by center, arc by edge, full circle | `arcCenter`, `arc`, `circle` | = |
| `P` `D` `L` / `R` / `E` / `C` | Dimension: linear, radial, leader, center | `alignedDimension`, `radialDimension`, `leader`, `centerDimension` | = |
| `P` `P` | Pad | `PadTool.placePad` (footprint editor) | = |
| `P` `B` / `P` `O` | Extruded 3D Body / 3D Body | footprint properties, 3D Models tab | new (5.10) |
| `E` `D` | Delete (pick objects) | `common.Interactive.deleteTool` | = |
| `E` `O` `S` / `R` | Origin set / reset | `gridSetOrigin` / `gridResetOrigin` | = |
| `E` `N` (also `Shift+F`) | Find Similar Objects | `EditorControl.findSimilar` (and `findSimilarFromSelection`, from the right-click menu) | new (#244) |
| `M` `M` / `M` `S` | Move / Move Selection | `InteractiveMove.move` | = |
| `M` `D` | Drag | `InteractiveRouter.Drag45Degree` | = |
| `M` `C` | Move Component (click the part) | `InteractiveEdit.moveComponent` | new (part 1 of #205) |
| `M` `B` | Break Track | `InteractiveRouter.BreakTrack` | = |
| `M` `X` | Move Selection by X, Y | `InteractiveEdit.moveExact` | = |
| `M` `I` | Flip Selection | `InteractiveEdit.flip` | = |
| `M` `O` | Rotate Selection | `InteractiveEdit.rotateCcw` | = |
| `S` `A` / `S` `B` (also `Ctrl+B`) | Select All / Board Shape and Contents | `selectAll` / `InteractiveSelection.SelectBoard` | new (#225) |
| `S` `N` | Select Net | `InteractiveSelection.SelectNet` | = |
| `S` `P` (also `Ctrl+H`) | Connected Copper: prompts for an object, selects the copper connected to it, and prompts again until a right click or Esc; starting it clears the selection | `InteractiveSelection.SelectConnectedCopper` | new (#237) |
| `S` `C` | Physical Connection | `InteractiveSelection.SelectConnection` | = |
| `S` `I` / `S` `E` | Inside Area / Lasso (a mode for the next drag) | `selectSetRect` / `selectSetLasso` | = |
| `S` `O` / `S` `U` / `S` `L` | Outside Area / Touching Rectangle / Touching Line: two clicks (or a drag) pick the rectangle or the line | `InteractiveSelection.SelectOutsideArea`, `SelectTouchingRectangle`, `SelectTouchingLine` | new (#237) |
| `S` `Y` / `S` `F` / `S` `K` / `S` `G` | All on Layer (the active one) / Free Objects (in no footprint) / All Locked / Off Grid Pads (center not on the grid) | `InteractiveSelection.SelectAllOnLayer`, `SelectFreeObjects`, `SelectAllLocked`, `SelectOffGridPads` | new (#237) |
| `S` `T` / `X` `T` | Toggle Selection: every selectable object the other way round | `InteractiveSelection.ToggleSelection` | new (#237) |
| `X` `A` (also `E` `E` `A`) | DeSelect All | `unselectAll` | = |
| `X` `E` / `X` `I` / `X` `O` / `X` `R` / `X` `L` | Lasso Deselect (a drag) / Inside Area / Outside Area / Touching Rectangle / Touching Line | `InteractiveSelection.DeselectLasso`, `DeselectInsideArea`, `DeselectOutsideArea`, `DeselectTouchingRectangle`, `DeselectTouchingLine` | new (#237) |
| `X` `Y` / `X` `F` | DeSelect All on Layer / Free Objects | `InteractiveSelection.DeselectAllOnLayer`, `DeselectFreeObjects` | new (#237) |
| `S` `X`, `Tab` / `Shift+Tab` | Select next / Select overlapped | - (KiCad has no step from the selection to the next connected or overlapped object) | - |
| `S` `S` | Physical Connection Single Layer | - (the connection walk has no stop at a layer change) | - |
| Component Connections, Component Nets, Room Connections | selections of a component's connections or nets, or a room's | - (no such selection in KiCad) | - |
| `A` `L` / `R` / `T` / `B` / `C` / `V` / `D` / `S` | Align and distribute | `AlignAndDistribute.*` | = |
| `J` `C` / `J` `N` / `J` `P` | Jump to component, net, pad | `Jump.component`, `Jump.net`, `Jump.pad` (a small entry box) | new (part 1 of #205) |
| `J` `S` | Jump to string | `Jump.string` (a small entry box; selects the text; again steps to the next) | new (#205) |
| `J` `A` / `J` `O` | Jump to absolute / current origin | `Jump.absoluteOrigin`, `Jump.currentOrigin` (`Ctrl+Home`, `Ctrl+End`) | new (part 1 of #205) |
| `V` `F` | Fit Board | `zoomFitObjects` | = |
| `V` `D` (also `Ctrl+PgDn`) | Fit Document | `zoomFitScreen` | = |
| `V` `A` / `V` `E` / `V` `Z` | Area / Selected / Zoom Last | `zoomTool` / `zoomFitSelection` / `zoomUndo` | = |
| `V` `B` (also `Ctrl+F`) | Flip Board | `Control.flipBoard` | = |
| `V` `S` (also `Alt+F5`) | Full Screen | `common.Control.fullScreen` | new (#217) |
| `V` `U` (also `Q`) | Toggle Units | `toggleUnits` | = |
| `N` `S` `A` / `N` `H` `A` | Show / hide all connection lines | `Control.showRatsnest` | = |
| `N` `S` `N` / `N` `H` `N` | Show / hide a net's connection lines | `EditorControl.showNet` / `hideNet` | = |
| `G` | Snap grid popup | the Altium steps of the grid list at the cursor (5.17) | new, small (5.7, #292) |
| `D` `R` | Design Rules: the rules editor, see [`rules-editor.md`](rules-editor.md); in Board Planning Mode `D` `R` is Redefine Board Shape | `DRETool.rulesEditor` | new (R3 to R10) |
| `D` `K` | Layer Stack Manager: the stackup as a table, and the via types, see [`layer-stack-manager.md`](layer-stack-manager.md) | `EditorControl.layerStackManager` | new (#247, part 1) |
| `D` `C` | Classes | `boardSetup` (Net Classes page) | = |
| `D` `I` | Import Changes from schematic | `common.Control.updatePcbFromSchematic` | = |
| `D` `U` | Update Schematics: back annotation, a count of the differences and then an Engineering Change Order (5.13) | Update Schematic from PCB | = |
| `D` `T` | Manage Layer Sets | layer presets (Appearance panel) | = |
| `D` `S` `D` | Board Shape > Define from Selected Objects: the selected closed shapes become the board shape on Edge.Cuts, replacing the old outline | `Control.boardShapeFromSelection` | new (#292) |
| `D` `S` `P` | Board Shape > Create Primitives From Board Shape: copies of the Edge.Cuts shapes on the active user layer (Dwgs.User otherwise) | `Control.boardShapePrimitives` | new (#292) |
| `D` `S` `C` | Board Shape > Define Board Cutout: the selected closed shapes join Edge.Cuts as cutouts; nothing selected draws a polygon on Edge.Cuts | `Control.boardShapeCutout` | new (#292) |
| `D` `R` (planning mode) | Redefine Board Shape: draw a polygon on Edge.Cuts that replaces the board shape | `InteractiveDrawing.redefineBoardShape` | new (#292) |
| `D` `D` (planning mode) | Edit Board Shape: select the Edge.Cuts shapes, to drag their corners | `Control.editBoardShape` | new (#292) |
| `D` `M` (planning mode) | Move Board Shape: select the Edge.Cuts shapes and move them alone | `Control.moveBoardShape` | new (#292) |
| `D` `N` | Netlist | `Control.showNetInspector` | = |
| `T` `D` | Design Rule Check: the Design Rule Checker dialog (Report Options, Rules To Check with Online, Batch and Severity) | `DRCTool.runDRC` | new (C6) |
| `T` `M` | Reset Error Markers | `DRCTool.resetErrorMarkers` | new (C6) |
| `Shift+V` | Browse Violations: the Messages panel on the violations (idle; while routing it is the via-size popup) | `DRCTool.browseViolations` | new (C6) |
| `T` `G` `A` | Polygon Pours > Repour All | `ZoneFiller.zoneFillAll` | = |
| `T` `G` `R` | Repour Selected | `ZoneFiller.zoneFill` | = |
| `T` `G` `M` | Polygon Manager | `Control.zonesManager` | = |
| `T` `G` `H` | Shelve Polygons | `ZoneFiller.zoneUnfillAll` | = |
| `T` `E` | Teardrops | `GlobalEdit.editTeardrops` | = |
| `T` `N` | Re-Annotate | `ReannotateTool.ShowReannotateDialog` | = |
| `T` `H` | Via Stitching | `InteractiveDrawing.drawViaStitchArea` | = |
| `T` `C` | Cross Probe | `EditorControl.crossProbe` | new (5.16) |
| (none) | Cross Select Mode (`Shift+Ctrl+X`; every letter of its name is taken in this menu) | `common.Control.crossSelectMode` | new (5.16) |
| `T` `B` | 3D Body Placement | footprint 3D Models tab | new (5.10) |
| `T` `P` / `O` `P` | Preferences | `openPreferences` | = |
| `O` `K` | Layer Stack Manager, as `D` `K` | `EditorControl.layerStackManager` | new (#247, part 1) |
| `O` `D` (also `Ctrl+D`) | View Options | Appearance panel, Objects tab | new, small |
| `O` `T` | Routing Options | `InteractiveRouter.SettingsDialog` | = |
| `O` `W` | Favorite Routing Widths: the rules editor on its Pre-defined Sizes page | `DRETool.predefinedSizes` | = |
| `R` `L` | Bill of Materials (the footprint fields table's Export tab) | `EditorControl.generateBOM` | new (#302) |
| `R` `N` | Netlist Status | `InspectionTool.ShowNetlistStatus` | new (#302) |
| `R` `B` | Board Information (the Board Report) | `InspectionTool.ShowBoardReport` | new (#302) |
| `R` `M` (also `Ctrl+M`) | Measure Distance | `measureTool` | = |
| `R` `P` | Measure Primitives | `InspectionTool.MeasurePrimitives` | new (#302) |
| `R` `S` | Measure Selected Objects | `InspectionTool.MeasureSelectedObjects` | new (#302) |
| `R` `R` `B` | Project Reports > Board Statistics (the old Board Information) | `InspectionTool.ShowBoardStatistics` | = |
| `R` `R` `R` | Project Reports > Clearance Resolution (the rules' answer for two objects) | `InspectionTool.InspectClearance` | = |
| `C` `C` / `C` `O` | Compile (the batch check with the saved settings, no dialog) / Project Options | `compileDRC` / `boardSetup` | new (C6) / = |

<a id="pcb-keys"></a>

### 6.4 PCB direct and in-command keys

| Key | Where | Function | KiCad action | |
|---|---|---|---|---|
| `L` | idle | View Configuration | show and focus Appearance, Layers tab | new, small |
| `L` | moving a footprint | flip to the other side | `InteractiveEdit.flip` (context alias) | new alias |
| `Space` / `Shift+Space` | moving | rotate CCW / CW | `rotateCcw` / `rotateCw` (context aliases) | new alias |
| `Tab` | moving, placing | properties | `InteractiveEdit.properties` | = |
| `Tab` | idle with selection | extend selection: segment, connected tracks, net | `SelectConnection` | = |
| `Q` | any | mm / mil | `common.Control.toggleUnits` | = |
| `Ctrl+M` | idle | measure | `measureTool` | = |
| `Ctrl+G` / `Shift+Ctrl+G` | idle | grid properties (the PCB editors: the Cartesian Grid Editor, `Control.cartesianGridEditor`; the schematic: the grid settings) / grid overrides | `gridProperties` / `toggleGridOverrides` | = |
| `Shift+E` | any | cycle snapping: active layer, all layers | `magneticSnapToggle` | = |
| `Shift+S` | any | cycle single-layer mode | `highContrastModeCycle` | = |
| `[` / `]` | any | mask level down / up | new actions | new |
| `Shift+C` | idle | clear highlight | `EditorControl.clearHighlight` | = |
| `Ctrl`+click | on a net object | highlight net | `editing.ctrl_click_highlight` on | = (setting) |
| numpad `+` / `-` | idle | next / previous visible layer | `layerNextVisible` / `layerPrevVisible` | new, small |
| numpad `*` / `Shift+*` | idle | next / previous signal layer | `Control.layerNext` / `layerPrev` | = |
| `Ctrl+Shift`+wheel | any | change layer | wheel hook | new, small |
| `PgUp` / `PgDn` | any | zoom at cursor | `zoomIn` / `zoomOut` | = |
| `Ctrl+PgDn` | any | fit | `zoomFitScreen` | = |
| `Home` / `End` | any | center on cursor / redraw | `zoomCenter` / `zoomRedraw` | = |
| `Ctrl+F` | any | flip board view | `Control.flipBoard` | = |
| `1` / `2` | idle | Board Planning Mode / back to the 2D layout | `Control.boardPlanningMode` / `Control.layoutMode2D` | new (#292, 5.7) |
| `3` | idle | 3D | `show3DViewer` | new (5.10) |
| `F5` | any | net color override on and off (#223) | `Control.netColorOverrideToggle` | = |
| `Ctrl+R` | selection | rubber stamp | `duplicate` | = |
| `Backspace` | idle with a segment selected | unroute segment and select the next | `unrouteSegment` | = (same key) |
| `Ctrl`+arrows | selection | nudge one grid step (`Shift` for ten) | new nudge actions | new |
| `Shift+H` / `Shift+G` / `Insert` | any | HUD on-off, HUD follows cursor, zero the delta | new HUD actions, `resetLocalCoords` | new (5.7) |
| `F11` / `F12` / `Shift+F12` | any | Properties, selection filter, Search | pane toggles | = |
| `Ctrl+Alt+G` | selection | gloss | `OptimizeSelected` | = |

Routing, from the list in section 3.4:

| Key | Function | KiCad action | |
|---|---|---|---|
| `Space` | toggle elbow side | `InteractiveRouter.SwitchPosture` | = |
| `Shift+Space` | cycle corner style | `InteractiveRouter.SwitchRoundingToNext` | = |
| `Shift+R` | cycle conflict mode | `InteractiveRouter.CycleRouterMode` | = |
| `Backspace` | undo commit | `InteractiveRouter.UndoLastSegment` | = (same key) |
| `Enter` | commit | `cursorClick` | = (same key) |
| `Ctrl`+click | autocomplete | `InteractiveRouter.AttemptFinish` | new mouse binding |
| `1` | look-ahead | toggle `fix_all_segments` | new action |
| `Shift+D` | loop removal | toggle `remove_loops` | new action |
| `Shift+W` / `Shift+V` | favorite widths / via sizes at the cursor | pop up `TRACK_WIDTH_MENU` halves | new, small |
| `3` / `4` | next width / via size | `trackWidthInc` / `viaSizeInc` | = |
| numpad `+`, `*` / `-` | next / previous layer with via | `layerNext` / `layerPrev` | = |
| `Ctrl+L` | select layer | `InteractiveRouter.SelLayerAndPlaceVia` | = |
| `2` | add via, stay on the layer | `InteractiveRouter.PlaceViaStayOnLayer` | new (#219): the via goes at the cursor and the route continues on the layer it was on |
| `6` | change via type | cycle through, blind, micro | new, small |
| `9` | swap to opposite route point | `InteractiveRouter.ContinueFromEnd` | = |
| `Tab` | edit width and via | `InteractiveRouter.CustomTrackViaSize` | = |
| `Shift+F1`, `` ` `` | key list | router context menu at the cursor | new (5.5) |
| right-click, `Esc` | drop this route, stay in routing | `cancelInteractive` | new (5.5) |
| `Shift+G` | length gauge: show or hide the net length in the heads-up display's routing line | `InteractiveRouter.ToggleLengthGauge` | new (#218), while routing only; idle it follows the cursor |
| `Ctrl+Shift+G` | gloss effort: off, weak, strong | `InteractiveRouter.CycleGlossEffort` | new (#218), while routing only; idle it toggles the grid overrides |
| `Shift+A` | accordion: finish the route and tune its length | `InteractiveRouter.StartAccordion` | new (#218): hands over to `tuneSingleTrack` or `tuneDiffPair` with the track just laid picked (5.8) |
| `Shift+C` | subnet swapping on and off | `InteractiveRouter.ToggleSubnetSwapping` | new (#218), while routing only; idle it clears the highlight |
| `Shift+T` | swap target subnet: the next nearest unconnected item | `InteractiveRouter.SwapTargetSubnet` | new (#218), while routing |
| `Shift+6` | pair gap: net class, then each other gap on offer | `InteractiveRouter.CycleDiffPairGap` | new (#218), while a pair is routed |
| `Shift+B` | pair width and gap together: the pair sizes | `InteractiveRouter.CycleDiffPairSizes` | new (#218), while a pair is routed; idle it is Place Design Block still |
| `1` / `2` | length tuner: decrease / increase the miter (corner radius) | `InteractiveDrawing.miterDecreaseWhileTuning` / `miterIncreaseWhileTuning` | new (#218), while tuning |
| `5` | cycle the pair's via pattern | - | not built: the pair placer has one via arrangement (5.8) |
| `L`, `/`, `7`, `8`, `Shift+F`, `Ctrl+W` | switch layer of trace, fanout via, next target, select transition, follow mode, clearance boundaries | - | - |

<a id="three-d-keys"></a>

### 6.5 3D viewer

| Key | Function | KiCad action | |
|---|---|---|---|
| `2` | back to the PCB editor | `showPcbEditor` | new |
| `0` | top view | `3DViewer.Control.viewTop` | = |
| `9` | rotate 90 degrees | new fixed-step rotate | new |
| `8` | isometric | new view preset | new |
| `Ctrl+F` | flip | `3DViewer.Control.flipView` | = |
| `PgUp` / `PgDn` | zoom | `zoomIn` / `zoomOut` | = |
| `Shift`+right-drag / right-drag | orbit / pan | canvas mouse handling | new / = |
| `L` | view configuration | `showLayersManager` | = |

<a id="right-click-menus"></a>

### 6.6 Right-click menus

Read live on 2026-11-27 (section 2). Altium does not build a menu per kind of object. Each editor has one base menu in
a fixed order, and what is under the cursor only adds entries or changes what a submenu holds, so an entry's position
never moves; entries that do not apply are disabled, not removed. The profile keeps that rule. "(K)" marks KiCad
commands that have no Altium line and are filed where an Altium user would look; KiCad-only submenus are shown only
for their kind, after Altium's own, so they never move an Altium entry.

Schematic, one base menu:

| Item | Shown | Contents (KiCad actions) |
|---|---|---|
| Find Text… | always | `common.Interactive.find` (Altium's Find Similar Objects has no schematic equivalent) |
| Clear Filter | always | `EditorControl.clearHighlight` |
| Wire | over a wire or a pin | `drawWires`, starting there |
| Place ▸ | always | the `P` tree of 6.1 |
| Part Actions ▸ | always | Update From Libraries (`updateSymbol`, available with no symbol); with a symbol: Change Symbol, Edit with Symbol Editor, Unit ▸ and Body Style ▸ (K), Edit Main Fields ▸ reference, value, footprint (K), Autoplace Fields (K), Toggle Fitted/Not Fitted (`setDNP`) and the other attributes, Show Datasheet (K), Select PCB Components (`selectOnPCB`) |
| Sheet Symbol Actions ▸ | over a sheet symbol | Open SubSheet (`enterSheet`), Place Sheet Entry (`placeSheetPin`), Synchronize Sheet Entries and Ports (`syncSheetPins`), Cleanup Sheet Pins, Edit Page Number |
| Sheet Actions ▸ | always | Leave Sheet, Page Settings |
| Pin Actions ▸ (K) | pin | KiCad's pin tricks: no-connect, wire stub, label from pin name; Swap Pins |
| Wire Actions ▸ (K) | wire or bus | Add Junction, Add Net Label, Add Port, Break Wire, Slice, Unfold From Bus, Select Connection, Assign Netclass |
| Port Actions ▸ (K) | label of any kind | Change To ▸ net label, port, off-sheet connector, directive, text |
| Align ▸ (K) | two or more items | the `A` tree (Altium's schematic menu has none) |
| Cross Probe | always | `EditorControl.selectOnPCB` |
| Cut, Copy, Paste | always | unchanged, Cut and Copy disabled with no selection, plus Paste Special and Duplicate (K) |
| Project Options… | always | `EditorControl.schematicSetup` |
| Preferences… | always | `openPreferences` |
| Properties… | over an object or with a selection | `InteractiveEdit.properties`, last |

Altium's Pin Mapping, Supplier Links (over a part), the sheet and part conversions, variants and code symbols have no
KiCad counterpart.

PCB, two forms: a short one over free space, and one fixed long one over any object or with a selection.

| Item | Free space | Object | Contents (KiCad actions) |
|---|---|---|---|
| Find Similar Objects… | yes | yes | `EditorControl.findByProperties` |
| Clear Filter | yes | yes | `EditorControl.clearHighlight` |
| Interactive Routing, Interactive Length Tuning | yes | - | `InteractiveRouter.SingleTrack`, `LengthTuner.TuneSingleTrack` (Altium's second line is Quick Routing) |
| Place ▸ | yes | yes | the `P` tree of 6.3 |
| Toggle Lock | - | with a selection | `EditorControl.toggleLock` (Altium shows a lock toggle over a pour) |
| Unions ▸ | - | yes | KiCad's groups: enter, leave, create, remove |
| Component Actions ▸ | - | yes | over a footprint or its pad: Move Component (`move`), Unroute Component (new, as `U` `U` `O`), Show Nets / Hide Nets (local ratsnest), Select Component Connections, Manage 3D Bodies (footprint properties, 3D Models tab), Update From PCB Libraries (`updateFootprint`), Change Footprint (K), Open in Footprint Editor (K), Swap Components (`swap`), Flip, Rotate (K); otherwise the entries that need a footprint are disabled |
| Polygon Actions ▸ | - | yes | Repour Selected (`zoneFill`), Repour All (`zoneFillAll`), Shelve Selected (`zoneUnfill`), Bring to Front / Send to Back (`zonePriorityMoveToTop` / `MoveToBottom`, with Raise and Lower), Polygon Manager (`zonesManager`), Add Cutout, Add Similar Polygon, Duplicate onto Layer, Combine Selected Polygons (`zoneMerge`); those that need a zone are disabled without one |
| Net Actions ▸ | - | over a track, via or pad | Show Nets / Hide Nets (`showNet` / `hideNet`), Highlight Net, Select Net, Assign Net Class, Properties (Net Inspector) |
| Pad Actions ▸ (K) | - | pad | Copy, Apply and Push Pad Properties, Swap Pad Nets |
| Track Actions ▸ (K) | - | track, arc, via | Drag (45 degree), Drag (free angle), Break Track, Change Track Width, Fillet Tracks, Select Connection, Unroute Selected, Switch Track to Next / Previous Layer, Route From Other End |
| Convert ▸ (K) | - | shapes | the convert-shape commands |
| Align ▸ | - | yes | the `A` tree with a selection; Altium shows only Position Component Text without one |
| Cross Probe | yes | yes | `InteractiveSelection.SelectOnSchematic` |
| Cut, Copy, Paste | yes | yes | unchanged, Cut and Copy disabled with no selection, plus Paste Special and Duplicate (K) |
| Applicable Unary Rules…, Applicable Binary Rules… | - | yes | `InspectionTool.InspectConstraints`, `InspectionTool.InspectClearance` |
| Violations ▸ (K) | - | DRC marker | marker items: exclude, next, previous |
| Preferences… | yes | yes | `openPreferences` |
| Properties… | - | yes | `InteractiveEdit.properties`, last |

Altium's Component Actions has a short form when no component is under the cursor (unroute, select connections,
swap) and a long one over a component, its text or its pad; with components selected it adds Move Component Origin
To Grid. Its xSignals and Room Actions submenus, and the polygon slice, explode, move and resize items, have no KiCad
counterpart. Zoom and Grid, which KiCad appends to every context menu, are dropped from both editors' menus: they
are `Z`, `V` and `G`.

<a id="keys-by-command"></a>

### 6.7 In-command keys by command

Read live on 2026-11-27 (section 2) from `Shift+F1` in each command. The core of 3.3 (`Tab`, `Space`,
`Shift+Space`, `Enter`, `Esc`, the zoom keys and the cursor keys) is in every list below and is not repeated. The last
column says what the profile does with each key: = it maps to an existing action or a context alias of 5.5; new, a
small action is wanted; - no KiCad counterpart, left out.

**PCB, moving a component (`M` `C`, `M` `M` on a footprint).**

| Key | Function | |
|---|---|---|
| `L` | flip to the other side | = (6.4) |
| `X` / `Y` | flip in X / Y | - (footprints flip sides, not in place) |
| `R` | cycle the pushing mode (ignore, push) | - |
| `Shift+Tab` | take the copper between the moving components along, or leave it | - |
| `N` | cycle the net-line connect mode (pad to pad and others) | - |
| hold `Ctrl` / hold `Shift` | align to component edges / to pads | - |
| `Shift+R` | toggle re-routing the component's tracks as it moves | `toggleComponentRerouteWhileMoving` (#295) |
| `Shift+Ctrl+G` | gloss effort | - |
| numpad `+` `-` `*` | next / previous / next signal layer | = (6.4) |

Its display reads the live DRC count and the rule being checked, then the move mode, pushing, re-route, object
count, net-line mode and gloss, each mode with the key that changes it.

**PCB, placing a line (`P` `L`).** On a copper layer this places track without the router, and its list is close to
the router's (3.4): `Backspace` removes the last segment, `Shift+R` the routing mode, `Shift+W` / `Shift+V` the
width / via pickers, `,` / `.` decrease / increase the arc setback, `/` connects to an internal plane, `1`
look-ahead, `2` adds a via with no layer change, `3` / `4` cycle the width / via-size source, numpad `+` `-` `*`
change layer. KiCad's `P` `L` is a graphic line (6.3), whose tool has none of these; only `Backspace` maps
(`undoLastSegment`). Track goes through the router.

**PCB, placing a dimension (`P` `D` …).** The core only, with the layer keys. The submenu holds linear, angular,
radial, ordinate, leader, standard, center, baseline, linear diameter and radial diameter; 6.3 maps the four KiCad
has.

**Schematic, wiring (`P` `W`).**

| Key | Function | |
|---|---|---|
| `Space` | toggle wire start / end mode (the corner flip) | = (6.2) |
| `Shift+Space` | cycle 90 / 45 / any angle | = (6.2) |
| `Backspace` | remove the last vertex | = (6.2) |
| `Ins` | insert a vertex | - |

The status bar shows the corner mode and the end it applies to. Dragging (`M` `D`) has the placing list below
without `Ins`, plus `Ctrl+Space` for the start / end mode.

**Schematic, placing a net label, port, power port or part.**

| Key | Function | |
|---|---|---|
| `X` / `Y` | flip | = (6.2) |
| `Ins` | copy the attributes of the object under the cursor | new |

The status bar names `Tab` and `F1`.

**Schematic, the move menu (`M`).** As 6.1, with Move Selection by X, Y, the four ordering commands and six
sheet-symbol and sheet-entry commands (flip along X / Y, swap side, reverse order, toggle the IO type of the selected
or all entries), disabled without a selection. The ordering and sheet-entry commands have no KiCad counterpart.

**PCB, placing a polygon pour (`P` `G`).** Outline placement starts at once, with no dialog first. `Backspace`
removes the last vertex, `Space` / `Shift+Space` toggle the elbow side / cycle the corner mode (shown as "90/45" in
the display), `,` / `.` change the arc setback by one step and `Shift+,` / `Shift+.` by ten, `1` toggles look-ahead,
`Enter` places a vertex, numpad `+` `-` `*` change layer. The view pans when the cursor passes the window edge.
KiCad's zone tool has the vertex, posture and layer keys; arc setback and look-ahead are left out.

**PCB, `Tab` while placing a polygon pour (#298).** Placement pauses, as Altium's does (capture, Altium Designer 21.7.2).
`Tab` is the `properties` action of the placement loop (`propertiesWhilePlacing`), which the pour's loop in
`DRAWING_TOOL::DrawZone` takes as a pause: the selection is cleared, the Properties panel is shown and titled "Polygon
Pour" with Net, Layer, a Name already filled in with a unique default, and Fill Style (Solid, Hatched, None), and a
pause symbol (`PAUSE_SYMBOL`, a disc with two bars the same size at any zoom) is drawn at the center of the canvas. A
click on the symbol, or `Tab` again, resumes; any other click places no corner. The panel shows these as the document
rows of `PCB_PROPERTIES_PANEL` (`ShowPlacementProperties`), so they are read from and written to the tool's state, not
to a selected object. Choosing a Layer there switches the editor's current layer, as it does in Altium. What is chosen
is used for the pour placed next (`ZONE_CREATE_HELPER::PARAMS`), and is applied at once to a pour already under way.
Net is a choice of the board's nets.

*Fill Style and its fields* (`BuildPourFillProperties`, `pcb/widgets/pour_fill_properties.*`), as recorded on #298
(2026-12-16). Under Net, Layer and Name comes Fill Style, then the chosen style's own fields; the others' are hidden
and show when the style changes (a document row's `isShown`):

- *Solid:* Remove Islands Less Than and the island area; Arc Approximation, the board's, read-only, as KiCad
  approximates arcs for the whole board; Remove Necks Less Than and the neck width (KiCad's minimum width, always on:
  unticked is the smallest the filler accepts, and the width is kept for ticking it again).
- *Hatched:* Track Width, Grid Size (the pitch: a line and the gap between two), Surround Pad With (Arcs, Octagons),
  Hatch Mode (90 Degree, 45 Degree, Horizontal, Vertical) and Min Prim Length.
- *None:* Track Width, read-only and unused, as a pour with no fill has only its outline; Surround Pad With and Min
  Prim Length.
- *Every style:* Pour Over (All Same Net Objects, Same Net Polygons Only, Don't Pour Over Same Net Objects) and Remove
  Dead Copper. Altium's Optimal Void Rotation is not offered (#704).

The fields edit a working copy of the pour's settings: the pour under way takes them at once, the pour placed next
takes them, and the next placement starts from them when it pauses again, so the last-used style shows, as in Altium.
Fill Style is Altium's three buttons, Solid, Hatched and None, across the whole row, and Hatch Mode its four (#760): a
document row's `presentation`, `SEGMENTED`, drawn by `ROW_CHOICE_CONTROL` over the row's empty, read-only grid cell,
which the panel places as the grid scrolls and hides with the row. A click, Left and Right, Home and End, or Space (the
next, round to the first) choose a button, and the fields beneath follow at once; Up and Down move to the row above or
below, as on any row, and moving onto the row with them gives its buttons the keys. The chosen button is filled with the
highlight color, the house accent a checked toolbar button is drawn in, moved darker on a light background or lighter on
a dark one until it stands at least 3:1 from the others by luminance (`RowChoiceColors`), and each button's name is
black, white or the panel's text color, whichever is at least 4.5:1 on its fill; the `RowChoiceControl` test checks both
on the house and platform themes. The control's label names the row and the choice ("Fill Style: Solid"), which a screen
reader announces where the platform gives a drawn control's label to one. Hatch Mode's buttons take the whole row, as
its four names do not fit beside a label. Where even the whole row is too narrow for them, as in the pane's default
width, every button shows its short form instead (90°, 45°, Horiz., Vert.; the row's `shortChoices`): all or none, so
the row reads as one, and switched as soon as any full name with its padding (6 pixels each side, scaled for the
display) is wider than its own button, measured in the control's font, so it follows the display's scale and a
translation's lengths (`RowChoiceShowsShortForms`). A wide pane shows the full names, as Altium does. A button's tooltip
and the control's label keep the full name ("Hatch Mode: 90 Degree"). A name that still does not fit, short form or none
given, ends in an ellipsis.

Pour Over is a drop-down across the whole row (`WIDE_LIST`), so its longest choice shows whole; a click, Enter, Space,
F4 or Alt+Down opens its list, and Left and Right step the choice.

Below the rows, the Outline Vertices table lists the corners placed so far, as Altium's: Index from 1, X and Y in the
user's units from the user's origin, and Arc Angle, 0 for every corner, since placement makes straight corners only.
It is a document table (`DOCUMENT_TABLE`, `PCB_PROPERTIES_PANEL::ShowPlacementProperties`), read when the panel is
built or refreshed in full; the corners cannot change while placement is paused. Not shown, as #760 left them out: the
"Hide preview" link and the style's illustration.

While a placement's rows are shown, the label column is as wide as the longest label shown, so every label is whole,
and the values have the rest (`doesFitLabelColumn`); a row across the whole width shows no label, so it does not
count. It is fitted again when the style shows other rows, and the splitter the user set is kept for everything else
the panel shows. Widening the pane for a placement was not chosen: it would move the canvas under the pointer
mid-placement.

*Esc*, as Altium's (#298, answer recorded 2026-12-16 in Altium Designer 21.7.2):

- While paused, Esc resumes placement. The corners placed so far and the rubber band from the last stay, nothing is
  placed or canceled, and Undo gets no step. The Properties panel is the board's again, and is hidden again if the
  pause showed it; Altium closes its panel.
- While placing, Esc closes the pour from the corners placed so far, as a right-click does, and placement stays
  active; before this, Esc discarded the outline.

`ui_polygon_pour_escape` checks both.

In the Polygon Manager, Cancel undoes a change of Fill mode with the rest: the pour keeps its fill mode, is not marked
modified, and leaves no step for Undo. Altium marks the pour modified at once and leaves the change for Undo; this
difference is deliberate (decided 2026-12-15 on #298), and `ui_pour_fill_page` checks it.

**PCB, placing a polygon pour cutout (`P` `Y`, #298).** As the owner decided (2026-12-12), a cutout is a rule area on
the current layer that keeps copper pours out and allows everything else (`POLYGON_POURS::MakePourCutoutSettings`). It
is placed as a pour is: at once with no dialog, the corner mode in the heads-up display, a right-click closing the
shape, and placement staying active. It is drawn as a dashed outline with no fill and no hatching
(`POLYGON_POURS::IsPourCutout`, which any rule area keeping only pours out satisfies, whoever made it), and placing it
asks for no repour.

**PCB, Polygon Rebuild (#298).** Altium Designer 21.7.2 has two preferences in PCB Editor > General, both off by
default, and so does Kictium (Preferences > PCB Editor > Editing Options, `PCBNEW_SETTINGS::m_RepourAfterModification`
and `m_RepourDependentPolygons`): "Repour Polygons After Modification" and "Repour all dependent polygons after
editing". After a change to the board (a `BOARD_COMMIT`), `POLYGON_POURS::PoursToRepourAfterEdit` picks what is
repoured at once:

- *Modified:* the pours the change itself modified.
- *Dependent*, as Kictium counts it: every pour whose copper the change may have touched, the pours it modified left
  out. That is each pour, not a rule area, that is on a copper layer the changed item is on (any layer when the item is
  on Edge.Cuts or Margin, as a board outline changes every pour) and whose bounding box meets the changed item's
  (`BOARD_COMMIT::propagateDamage`, which KiCad's own automatic refill also uses). A changed pour counts as a changed
  item, so pours overlapping it are dependent too. Nets do not matter, and the test is the bounding boxes', not the
  exact shapes'.
- Neither option repours a shelved pour or one with no fill (None, the outline only).

What Altium counts as dependent is not known: its UI gives no definition, and only an internal routine name
(`ProcessDependentPolygons`) was found. The definition above is an assumption, kept from #709, until an experiment in
Altium settles it (two overlapping pours, one edited with the option on, seeing which repour).

**Schematic, the other placements.**

- Bus (`P` `B`): the wiring list exactly, `Ins` included.
- Bus entry (`P` `U`) and port (`P` `R`): the placing list (`X`, `Y`, `Ins` copy attributes). A port takes two
  points, the second setting its length.
- Sheet symbol (`P` `S`): first corner, then size, with the display showing the box's delta. Rotation and `Ins`, but
  no `X` / `Y` flip.

**Moving a selection.** Dragging a schematic selection (`M`, Drag Selection) draws the dragged objects faded and has
the dragging list. Moving a PCB selection (`M`, Move Selection) has Move Component's list and display, the DRC count
updating live; if the selection holds locked items, Altium asks whether to continue once the reference point is
picked. KiCad asks nothing and skips locked items; the profile keeps that.

**Length tuning (`U` popup; single nets and differential pairs).** Until a track is picked, the display asks for one
and the key list holds only Help; picking a track that is not part of a pair, in pair tuning, is refused with a
message. Then: `Shift+G` toggles the length gauge, `,` / `.` decrease / increase the amplitude, `1` / `2` the miter,
`3` / `4` the spacing, `Space` cycles the pattern style, `Ctrl`+drag rotates the pattern and `R` toggles 45-degree
snapping while rotating, `Tab` pauses, numpad `+` `-` `*` change layer. The display shows the net length and the
target. The digits mean something else here than when routing, as the PCB line list above shows: the in-command
keys belong to the command (5.5). **As built (step 5):** `,` / `.` the amplitude down / up and `3` / `4` the spacing down / up, as
aliases of the drawing tool that runs the tuner (5.8); `1` / `2` are not bound, since KiCad's tuner has no miter or corner action; the
length gauge, the pattern style, the rotation and the pause have none either.

**Differential-pair routing (`U` popup).** Started on a pad of one net of a defined pair; if the other net has nothing
near the pick, a message says so and the command keeps waiting. Its list is the fullest routing set: everything in
3.4, plus `5` cycles the via pattern, `Shift+6` the gap source and `Shift+B` the width and gap sources together, with
checkmarks on the toggles that are on (loop removal, subnet swapping). The display adds the gap source, and the
length of each net of the pair with their difference against the allowed delta. Inside routing `Ctrl+W` shows
clearance boundaries, where idle it starts routing. Defining a pair asks only for the positive net, the negative net
and a name.

**The Route menu (`U`).** Active routing, interactive routing, interactive differential-pair routing, the two quick
routing modes and multi-routing; gloss and retrace selected; single and pair length tuning; then fanout, autoroute,
subnet jumpers and unroute submenus. 6.3 maps the KiCad ones.

**The pickers.**

- `G` on the PCB, the grid menu at the cursor: seven mil steps (1 to 100) and six mm steps (0.025 to 2.5), then grid
  properties (`Ctrl+G`), the global snap grid (`Shift+Ctrl+G`) and separate X and Y snap submenus. KiCad's grid list
  at the cursor (5.17) has the steps and the two submenus; the global snap grid is the grid overrides.
- `Shift+W`, a modal "Choose Width" dialog: the favorite widths in imperial and metric columns with the current one
  highlighted, and "Apply To All Layers". `Shift+V`, a modal "Choose Via Sizes" dialog: the via definitions in use,
  each with its source (local or a rule), and the diameter and hole of the one selected. The favorites are a
  preference. The KiCad form stays a menu at the cursor (6.4): the board's track widths and via sizes are already a
  list.

**The heads-up display while routing.** The cursor position and delta, the active layer, the snap grid and the
hotspot snap distance; one line with the corner style, conflict mode, the width and via-size sources, the via span
and the gloss effort; and one with the net name, the routed length and the size of the current segment. The status
bar repeats the mode line, layer tabs other than signal layers gray out, and the uncommitted look-ahead segment is
drawn red and hatched. 5.7's HUD and 5.8's look-ahead cover these.

**What this changes in 6.4.** `3` and `4` while routing step to the next track width and the next via size
(`trackWidthInc` / `viaSizeInc`), as 6.4 says. They do not cycle where the width and via size come from (user choice, rule
minimum, preferred, maximum), which is Altium's own `3`: the owner decided this on 2026-11-28, closing the question step 4
(#137) left open. KiCad's sources, the net class, the list and the custom size, are chosen in the width menu (`Shift+W`).

<a id="order-of-work"></a>

## 7. Order of work

Each step is one issue and one or more `fix/<issue>-<slug>` branches, mergeable alone, with the profile off by
default until step 3 is in. An umbrella issue links them.

| Step | Content | Size | Done when |
|---|---|---|---|
| 1 | Profile switch (5.1), profile hotkey layer and per-profile user file (5.2), tests | M | Selecting the profile changes a handful of test bindings and back; `kicad` profile byte-for-byte unchanged; hotkey editor resets to profile defaults |
| 2 | `MENU_DEF` and builders (5.4); schematic and PCB trees; menu bars built from them | M | Menu bars follow section 6 with working mnemonics on Windows and GTK; tree tests pass |
| 3 | Sequence engine (5.3) with the root actions; the full profile hotkey tables for direct keys (6.2, 6.4) | L | Every sequence in 6.1 and 6.3 marked "=" runs when typed fast with no menu shown, and from the menu when typed slowly, on Linux and Windows |
| 4 | Command conventions (5.5): context aliases, right-click cancels, key list, `Tab`; mouse preset (5.6) | M | A part can be placed, rotated with `Space`, edited with `Tab`, and the command left with two right-clicks; wires end on right-click keeping clicked vertices |
| 5 | Routing keys (5.8): bindings, width and via popups, look-ahead and loop-removal toggles, `Ctrl`+click finish, visible-layer stepping, `Ctrl+Shift`+wheel | M | A two-layer route with a layer change, a width change and a mode change can be made using only the keys in 6.4 |
| 6 | Views (5.7): `L`, transparent 2D preset, Altium classic color theme, `Shift+S`, mask level, grid popup | M | The preset reproduces the opacities in 3.5 in the classic colors; the three single-layer states cycle |
| 7 | Layer tab bar (5.7) | M | Tabs track layer visibility, color and the active layer both ways |
| 8 | Heads-up display (5.7), with the routing line | M | Position, delta, layer, net under cursor, and router state update live without measurable frame cost |
| 9 | Schematic behaviors (5.9): `Ctrl`+drag inversion, label auto-increment, sticky defaults, nudge | M | As described in 5.9 |
| 10 | 3D step 1 (5.10): `2`/`3`, camera kept, view keys, orbit modifier | S-M | `3` then `2` returns to the same 2D view; `3` again shows the same camera |
| 11 | In-place text editing (5.9) | L | `F2` edits a value on the canvas and commits through undo |
| 12 | Panels and toolbars (5.11) | S-M | - |
| 13 | 3D step 2: docked 3D canvas; importer support for extruded bodies | L | Docked canvas built (5.20, #443 T4 and T5); the importer for extruded bodies is not started (#206) |
| 14 | Right-click menus rebuilt from `MENU_DEF` trees (5.4, 6.6), both editors | M | The idle right-click menu follows 6.6 for free space, a part, a wire, a label, a sheet, a footprint, a track, a pad and a zone; the action-set test passes |

Step 14 is numbered last only so the earlier numbers keep matching their issues; it needs step 2 alone and belongs
right after step 3. Steps 1 to 4 give most of the benefit and have no dependency on the rest. 5 to 8 can go in parallel after 3, as can
9 and 10.

<a id="testing-history"></a>

## 8. Testing

- **Unit, no GUI** (`qa_common`): the sequence state machine (complete, partial, mistyped, `Esc`, timer, nested
  submenus, a key that is both a child mnemonic and a hotkey); profile table parsing and layering; every action
  name in a profile table and in a menu tree resolves to a registered action (run in `qa_sch` and `qa_pcb`,
  where the actions are linked); mnemonics unique within each menu; no two actions in one scope and one tool share
  a key after resolution; the `kicad` profile resolves to exactly the compiled defaults.
- **Settings**: the new keys load with defaults and need no migration; switching profile and back restores every
  binding and the user file of each profile is untouched by the other.
- **By hand, per platform** (Linux first, then Windows, then macOS), a short script per step: the "done when"
  column, typed at speed. Fast typing is the thing unit tests cannot see: check for dropped second keys on GTK.
- Follow the fork's rules: warnings are errors, upstream code style, 120 columns, American spelling, no pragmas.

<a id="decisions"></a>

## 9. Decisions

Taken by the owner on 2026-11-26.

1. **Name.** "Altium-style" in Preferences; setting value `altium`.
2. **Colors.** The profile starts in Altium's classic colors, with the transparent 2D view of section 3.5 as the
   default for a new project.
3. **Menu delay.** The popup appears after the short pause of section 5.3 (300 ms), adjustable, 0 for at once.
4. **Ports.** `P` `R` places a hierarchical label; `P` `C` places a global label.
5. **Docked 3D.** Decided for, after step 10 had been used: the 3D view docks in the Board tab (#443 T4 and T5, 5.20),
   and the separate window stays as View > 3D Viewer.
6. **Right-click menus.** Rebuilt in Altium's structure, not just reordered (5.4, 6.6, step 14).
7. **Default.** Altium-style is the profile a new configuration starts with in the Reckless build
   (`KICAD_HOUSE_INTERACTION` ON with the other house options), from step 3 on (2026-11-27).

Settled earlier from the owner's own Altium preferences: the wheel scrolls and `Ctrl`+wheel zooms; a plain drag in
the schematic keeps wires attached and `Ctrl`+drag does not; in-place text editing is wanted; routing starts with
look-ahead off.

**Undo and redo (#300).** One `Ctrl+Z` undoes each of these as a whole, and `Ctrl+Y` redoes it: a component move, an
interactive route (every segment and via from the first click to the end of the route: the router commits to the
board once, when the route ends, in `LINE_PLACER::CommitPlacement`), a Repour All, a polygon pour placement, a
re-annotation and a component placement. The Edit menu reads plain "Undo" and "Redo" (never "Undo Routing"), and
"Nothing to Redo" when redo is grayed. A new action after an undo clears the redo list, as in KiCad; whether Altium
keeps the undone entries in its history (move, undo, redo, undo, then a new route) is still to be confirmed on screen
before this is changed.

<a id="risks"></a>

## 10. Risks

- **Upstream churn.** The menu bar files, `tool_manager.cpp`, `action_manager.cpp` and `router_tool.cpp` change
  often upstream. Keeping the profile's code in its own files with one-line guarded hooks keeps rebase conflicts
  small; the name-resolution tests catch actions that upstream renames or removes.
- **Sequences on macOS.** Native menus have no mnemonics; the engine-owned key handling in 5.3 is the mitigation,
  and macOS is the last platform to verify.
- **Keys the profile frees.** KiCad users who try the profile lose single-letter keys. That is the point, but the
  hotkey editor must make the per-profile sets and the reset clear.
- **Text controls.** Sequences must never fire while a text control has focus; the dispatcher already ignores keys
  then, and the in-place editor (step 11) must keep that true.
- **Same key, different meaning.** The context aliases rely on `RunHotKey`'s priority for the active tool. Each
  alias needs a test or a manual check that the idle meaning does not fire mid-command, and the reverse.
