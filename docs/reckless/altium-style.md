# Altium-style menus, keys and views on KiCad's functions

This is the reference for how Kictium's Altium-style interaction behaves now: what each key, menu and view does, and
which code does it. Kictium is Altium-style only (#208): there is no switch between ways of working, and no KiCad-style
branch to fall back on. Read `RECKLESS.md` first; every rule there applies.

The design as it was planned, the record of how each part was built, what was studied in Altium and the mapping tables
the keys and menus were made from are in the frozen history, [`altium-style-history.md`](altium-style-history.md).
Where the two differ, this file is right. Cite a section of either by its anchor (`altium-style.md#routing`,
`altium-style-history.md#pcb-sequences`), never by a number: `tools/reckless/check_design_note_citations.py` enforces
it. A symbol named in backticks is where the behavior is; search for it, as line numbers drift.

<a id="goal"></a>

## Goal and scope

A long-time Altium Designer user sits down at Kictium and works from finger memory: the same menu grouping, the same
two- and three-key sequences (`P` `W` places a wire, `P` `T` routes a track, `T` `G` `A` repours all pours), the same
keys inside a command (`Space` rotates, `Tab` edits what is being placed, `Backspace` takes back the last segment), and
the same way of looking at a board (layer tabs, a transparent 2D stack, single-layer mode, `2` and `3`).

KiCad does the work: Kictium changes how the user reaches a function, not the function, and where KiCad does a job a
little differently it maps to it rather than re-implementing Altium's engine. Priorities follow how often a thing is
done: schematic entry, then two- and four-layer boards routed by hand, then 3D. Only functional conventions are
reproduced (where a command sits, which key reaches it, what a key does in a command), never Altium's artwork, icons,
help text or dialog designs. File formats are separate work. Features with no KiCad function behind them (ActiveRoute,
rooms, xSignals, unions, snippets, harnesses, device sheets, the variants UI, the Situs autorouter) are left out of the
menus, not shown disabled; each tree lists its deliberate omissions (`PcbMenuOmissions()`, `SchMenuOmissions()`,
`FootprintMenuOmissions()`, `SymbolMenuOmissions()`), which a test reads, so a decision is told apart from a loss.

<a id="no-profile-switch"></a>

## How it is put together

There is no interaction profile, no setting that chooses one and no build option for it. The callers hold the
Altium-style answer directly. Settings that once had a value of -1 meaning "follow the profile" are ints that are on
unless they are 0: `input.right_click_cancels`, `input.in_place_editing`, `pcb_display.live_3d_refresh_mode`,
`board.auto_track_width_mode` and `project_defaults.board_opacity.profile_look` default to 1, and
`display.stack_draw_order`, `aui.layer_tab_bar` and `aui.heads_up_display` to -1, which reads as on
(`IsStackDrawOrderOn()`, `IsLayerTabBarShown()`, `IsHeadsUpShown()`). A file that stores 0 or 1 keeps it.

- **The mouse preset** is a new configuration's default; an existing one whose `input.is_mouse_preset_applied` is
  false gets it once at startup with an info bar (`COMMON_SETTINGS::ApplyMousePresetOnce`; the key was
  `input.altium_mouse_preset_applied` before #899 and is migrated). The PCB editor's `Ctrl`+click highlight follows
  with `editing.is_mouse_preset_applied`.
- **One user hotkey file,** `user.kictium.hotkeys` (`UserHotKeyFileName()`). While there is none, the file under its
  earlier name, `user.altium.hotkeys`, is read (`UserHotKeyFileToRead()`); a save writes the present name and leaves the
  earlier file in place. A `user.hotkeys` left by a KiCad configuration is not read.

Where the code is:

```
common/interaction/default.hotkeys             the default key table, embedded at build time
{include,common}/hotkey_defaults.*             the layer of hotkey resolution built from the table
include/{key_sequence,menu_def}.h, common/interaction/   the sequence state machine (no wx), menu trees, builders
{include,common}/tool/key_sequence_controller.*   the timer, status bar and hint of a pending sequence
sch/interaction/, pcb/interaction/, gbr/       the editors' menu bar and right-click trees (*_menus.cpp)
{include,common}/view_presets.*                the two 2D view presets, the first-run theme, the mask level step
include/slow_click.h, include/camera_drag_mode.h   the slow second click; what a drag does to the 3D camera
```

The `common` library is static and linked into every module, so the default layer is rebuilt from the embedded table
where it is needed (`BuildDefaultHotKeyLayer()`), never kept in a static.

<a id="hotkey-layers"></a>

## Hotkey resolution

An action's keys resolve in layers: its compiled default, then the legacy hotkey file of its editor (the schematic's
and the PCB editor's only, `ReadLegacyHotkeyMaps()`), then the default table, then the user file
(`ResolveDefaultHotKeys()`, `ReadHotKeyConfigIntoActions()`). The table is in the `user.hotkeys` format: action name,
key, alternate key, separated by tabs, `#` for a comment (`ParseHotKeyTable()`). It says `Ctrl+` and `Alt+`;
`PlatformKeyNames()` spells them `Cmd+` and `Option+` on macOS.

- **A key the table binds is taken** (`ApplyHotKeyLayer()`): an action the table does not name loses it, so KiCad's
  single-letter defaults drop out instead of fighting the sequence roots. A key is taken in the scope of the action
  that binds it (`DEFAULT_HOTKEY_LAYER::m_takenKeysByScope`): a `common.` action in every editor, a `sch.` or `pcb.`
  action in that editor only, so the editors can give a key different meanings. An action of the running tool keeps
  its key where a root takes the letter, because in-command keys win, as in Altium.
- **The user file holds only differences** (`WriteUserHotKeyConfig()`): an action whose keys differ from its resolved
  defaults is written, an action the user unbound is written with empty keys, and an action set back to its default is
  dropped, so a later change to the table reaches every action the user never changed. In the hotkey editor "Reset to
  defaults" means the resolved defaults (`HOTKEY_STORE::ResetAllHotkeysToDefault`), and conflicts are checked on them.
- **Every action the table names is registered**: `UnregisteredActionNames()`, run by the QA executable of each editor.

<a id="key-sequences"></a>

## Key sequences

A sequence is a path through a menu tree. Each root letter is a real `AS_GLOBAL` action (`common.Sequence.place` on
`P`, `common.Sequence.edit` on `E`, and so on; `sch.Sequence.zoom` on `Z` and `pcb.Sequence.route` on `U` are one
editor's), so the hotkey editor, the conflict check and user remapping work with no special case, and an `AS_CONTEXT`
action of a running command can claim the same letter.

- **Pending.** A root enters the pending state at its menu in the frame's trees (`TOOL_MANAGER::BeginKeySequence`,
  `TOOLS_HOLDER::GetKeySequenceSpec`: the schematic, PCB, footprint and symbol editors, the Gerber viewer, the simulator
  and the project manager). The next key is looked up among that menu's children by key before normal dispatch
  (`TOOL_MANAGER::DispatchHotKey`, `KEY_SEQUENCE_CONTROLLER::Handle`): a leaf runs and ends the sequence, a submenu
  becomes the node, `Esc` or a mouse button abandons it, and any other key abandons it and is dispatched as usual, so a
  mistype costs nothing. The keys typed so far show in the status bar's tool field.
- **The menu is a hint, not the mechanism.** If the sequence is not complete within `input.key_sequence_hint_delay_ms`
  (300 ms; 0 for at once; Preferences > Common), the node's menu is shown at the cursor: the native popup on Windows
  and GTK, whose mnemonics take the next letter. On macOS a native menu runs a modal loop that gives the engine no keys
  and fires the first bare-letter key equivalent anywhere in its tree (#144), so the hint is a window the program draws
  (`KEY_SEQUENCE_POPUP`) that never takes the focus: the engine keeps reading keys, the window follows its node, and a
  click on an enabled row types its letter. Its rows come from the same tree (`BuildKeySequenceRows()`), disabled ones
  dimmed. `KICAD_KEY_SEQUENCE_POPUP=1` forces the window on any platform, `0` the native menu (`UsesPopupWindow`).
- **Inside a command,** view sequences still work (`V` `F` while routing): the engine does not cancel the running tool.
- **A frame takes only its own roots** (#938). `COMMON_CONTROL` has a transition for each root of the frame's spec and
  no other, so a root the frame lacks passes its letter on to the frame's own action on that key. That action keeps
  the letter only where `default.hotkeys` names it: a `common.*` root's key is otherwise taken from every action, and
  an action's resolved key is one for every frame of a program (it is stored on the shared `TOOL_ACTION`). So the
  table names the two cases: `R` runs the simulation in the simulator, which has no Reports root, and `P` (sketch
  polygons) and `D` (show D-codes) are the Gerber viewer's, which has no Place or Design root. The table cannot give
  back a `common.*` action's letter in one frame of a program and not another, as the symbol editor shares the
  schematic editor's program, where `D` is the Design root.
- **A frame lends a common root's letter to one entry of its own** (#952). Where a frame lacks a root, its tree can
  put an entry of its own at the top level on that letter (key-only, so no menu bar shows it), and the frame lists the
  root: the root then runs that entry at once (`KEY_SEQUENCE::Enter` gives `RUN_ACTION`), and nothing is pending. The
  symbol editor has no Design menu, so `D` alone shows the datasheet there, KiCad's stock key, and Reports > Show
  Datasheet keeps `R` `D`. The data does what the table cannot, per frame, with keys still resolved once per program.
  The simulator's and the Gerber viewer's lines in the table above (#938) could move to this later.
- **A tree control gives up only the letters that are roots or hotkeys** (#937). The project manager's file tree is
  not an input control (`KIUI::IsInputControlFocused` lists text entries, lists, choices and the like), so while it
  has the focus a key the frame binds, a root's letter among them, goes to the frame, and every other letter reaches
  the tree's type-to-find. That is how KiCad has always treated hotkeys there, and it is kept: listing the tree as an
  input control would cost every hotkey while it has the focus, to give type-to-find back the handful of letters that
  are roots.

<a id="menus-as-data"></a>

## Menus and right-click menus

The menu bar, the sequence engine and the right-click menus read one tree, so they cannot drift. A `MENU_DEF`
(`include/menu_def.h`) is a leaf (an action), a submenu, a separator or a slot the frame fills at run time (recent
files, plugins). Its key (`Key()`) is both what picks the entry in an open menu and the next letter of a sequence,
unique within a menu. The key is the entry's, not its label's (#937): `M::Item( 'R', _( "&Run Simulation" ), ... )`
gives it, and the label's `&` has no say. A translation or a new wording moves the label's `&` but never the key, and
every menu shows a label with the key's letter marked (`MarkLabel()`: the label's own marker where it is on that
letter, else the first word that starts with it, else the first such letter, else ` (&K)` after the text, as
translations do; a right-hand column after a tab is left alone). A key that is no letter of its label's words is shown
that way by design: Cross Select Mode is `T` `X` after its `Shift+Ctrl+X`, shown "Cross Select Mode (X)", every
letter of its name being taken in the PCB editor's Tools menu. Every menu-bar entry has a key, slots included, but one
kind: an entry made from data at run time (`Generated()`: Place > Constraints, one per constraint action, and the
symbol editor's modes) takes none. Right-click menus carry no keys. `tools/reckless/add_menu_keys.py`
wrote each tree's keys in from the letters its labels marked, and its `--check` shows nothing else changed. An entry
may be key-only (`m_isKeyOnly`), may run another action for a key than for a click (`m_keyAction`: a sequence zooms
about the cursor), and may work out its caption when shown (`m_caption`).

- **A slot's key chooses what the frame put there** (#975). `BuildActionMenu()` records the items that fill each slot
  and marks the slot's key on a single one, whatever label the frame gave it: the Quit slot of an editor under the
  project manager shows "Close (Q)". The engine answers `RUN_SLOT` with the slot, and the controller finds the live
  items in the frame's menu bar (`FindSlotItems()`) and brings their state up to date. One item gets the event a click
  sends; a submenu (Language, Open Recent, External Plugins) is popped up, and so are several items (View > Next Tab and
  Previous Tab in the four editors with tabs, macOS only). It runs after the key's dispatch, as Quit and Close take the
  frame and the controller away. An empty slot takes its key and does nothing, and the hints leave it out. View > Layer
  Preset Switcher (`V` `H`, macOS) finds Control up, so it changes to the other recent preset, as a tap of Ctrl+` does.
  On macOS the symbol and footprint editors show Next Tab in View as well as in Window: a tool action's hotkey cannot
  name the physical Control key, so View's two items carry Control+Tab (#1028).
- **Menu bars.** `BuildMenuBar()` makes each editor's bar from its tree (`SchMenuBar()`, `PcbMenuBar()`,
  `FootprintMenuBar()`, `SymbolMenuBar()`, `GerbviewMenuBar()`), built on each call so labels follow the language. They
  follow Altium's grouping, keep only what KiCad can do, and file KiCad-only commands where an Altium user would look
  (Net Inspector under Design); Preferences is `T` `P`. A test per tree checks that every action exists, every entry
  has a key and keys are unique, every label marks its key, and every row of its key table runs through the engine, a
  second time with the labels of the entries that give their keys replaced by `x`, so a key read from a label fails
  (`qa/tests/common/menu_tree_checks.h`).
- **Right-click menus.** With no command running, the selection tool shows a tree (`SchContextMenu()`,
  `PcbContextMenu()`, built by `BuildConditionalMenu()`) in Altium's fixed order: Find Text, Clear Filter and Find
  Similar Objects; Place (the `P` tree); the Actions submenus of the kinds of object; Align, Cross Probe, the clipboard
  and Properties last. Each entry's condition is KiCad's own for the same action, and an entry whose condition is false
  is disabled in place, never removed, so every entry keeps its position. KiCad-only commands sit in their object's
  Actions submenu, and the tests compare the action sets with the tools' own menus
  (`qa/tests/common/context_menu_checks.h`), so nothing is lost. Altium's captured trees are
  [`altium-style-history.md#right-click-menus`](altium-style-history.md#right-click-menus). A command's own menu is not
  one of these: it is the key list's.

<a id="in-command-keys"></a>

## In-command keys and the mouse

`ACTION_MANAGER::RunHotKey` prefers the context action of the tool highest on the stack, so most in-command keys are
plain bindings to a tool's own actions. A key that means one thing idle and another inside a command (`L` shows the
Appearance panel idle and flips a footprint during a move) is bound to an alias, an `AS_CONTEXT` action of the tool
whose loop runs that forwards to the real action (`TOOL_ACTION_ARGS::ForwardTo()`): `sch.InteractiveMove.*WhileMoving`,
`sch.InteractiveDrawing.*WhilePlacing`, `pcb.InteractiveEdit.*WhileMoving` and `pcb.InteractiveDrawing.*WhilePlacing`
(rotate, mirror or flip, properties). A running command's alias wins a sequence root's letter.

- **Right-click ends a command.** With a tool other than the selection tool running, a right-click without a drag is a
  cancel (`TOOL_DISPATCHER::doesRightClickCancel`, `input.right_click_cancels`): it drops the current item and stays in
  the tool, and a second one leaves. It carries `TOOL_EVENT::CANCEL_FROM_RIGHT_CLICK`, by which the wire tool keeps
  the wires as they stood at the last click, and a paused pour ignores it.
- **The key list.** `Shift+F1` and `` ` `` (`common.Control.showToolContextMenu`) show the running tool's own menu,
  its commands with their keys, which is Altium's in-command shortcut list.
- **`Tab`** is properties in every placement and move loop and `CustomTrackViaSize` in the router: KiCad's dialog,
  where Altium pauses with a panel. Placing a polygon pour, `Tab` does pause (`DRAWING_TOOL::DrawZone`): the Properties
  panel shows the pour's Net, Layer, Name and fill rows (`PROPERTIES_PANEL::ShowPlacementProperties`,
  `BuildPourFillProperties()`) under a pause symbol (`PAUSE_SYMBOL`) until `Tab`, `Esc` or a click on it. KiCad's Next
  Net Item, which held `Tab`, is `E` `S` `N`.
- **`Tab` idle in the PCB editor is Select Next** (`pcb.InteractiveSelection.SelectNext`, R20 in
  [`interactive-routing.md`](interactive-routing.md), #521, #1095), a stage a press in a cycle, as Altium's is: the
  selected track's whole routed connection, then the pads at its ends, then the selection the cycle began with
  (`PCB_SELECTION_TOOL::SelectNextConnected`). A selection changed between presses begins a new cycle. It picks nothing
  at the cursor: with no copper selected `Tab` does nothing. The whole net is not a stage of it: it is Select All Tracks
  in Net (`S` `N`) and the last stage of Select/Expand Connection (stock `U`, `S` `C`). It is a global action, so every
  command's own `Tab` above wins while that command runs. It has no stock key and is in no menu (GTK refuses `Tab` as
  a menu accelerator).
- Altium's own in-command lists, command by command, are in
  [`altium-style-history.md#keys-by-command`](altium-style-history.md#keys-by-command).

<a id="mouse"></a>

### The mouse

The mouse preset (`COMMON_SETTINGS::ApplyMousePresetOnce`) is the owner's own Altium setting: the wheel scrolls,
`Shift`+wheel scrolls sideways, `Ctrl`+wheel zooms, right-drag pans, middle-drag zooms, all editable in Preferences >
Mouse and Touchpad. Autopan (`input.auto_pan`) scrolls at up to `input.auto_pan_speed`, 1200 pixels a second, in
proportion to how far past the edge the pointer is. In the PCB editor `Ctrl+Shift`+wheel changes the active layer
(`PCB_ACTIONS::LayerActionForWheel`: idle through the visible layers, while routing through the copper with a via);
`Ctrl`+click highlights a net (`editing.ctrl_click_highlight`), `Shift+Ctrl`+click adds one (`highlightNetAdd`),
`Shift+C` clears; and `Ctrl`+middle-click is Board Insight, every object under the cursor in the clarification menu
(`PCB_SELECTION_TOOL::Main`).

<a id="pcb-views"></a>

## PCB views

The view keys are actions of `PCB_CONTROL` (`pcb/tools/pcb_control.cpp`), in the PCB and footprint editors.

- **`L` and `Ctrl+D`** (`pcb.Control.showAppearanceLayers`, `showAppearanceObjects`) show the Appearance panel, select
  its Layers or Objects tab and focus it; `L` typed in the panel gives the focus back to the canvas
  (`APPEARANCE_CONTROLS::FocusKeyOf`). Inside a move `L` is still the flip, the alias winning.
- **Single-layer mode.** `Shift+S` (`highContrastModeCycle`) cycles Normal, Dimmed and Hidden; through-hole pads and
  vias stay fully drawn (`PCB_RENDER_SETTINGS::IsThroughHoleKept`). `[` and `]` (`maskLevelDown`, `maskLevelUp`) step
  `appearance.hicontrast_dimming_factor` by a tenth (`SteppedDimmingFactor()`). The magnetic snap toggle is `Shift+E`.
- **Net highlight** keeps 60 % of the brightness of what it does not highlight, apart from the mask level
  (`PCB_RENDER_SETTINGS::HIGHLIGHT_KEPT_BRIGHTNESS`). Live highlighting of the net under a resting cursor is off by
  default (`aui.live_highlight_on`; `LIVE_HIGHLIGHT_RAMP`). `F5` (`pcb.Control.netColorOverrideToggle`) switches the
  net color override for the whole board; Appearance > Nets, right-click, has Change Net Color and Display Override
  (`board.nets_without_color_override`).
- **Themes and presets.** Kictium Standard 2D and Kictium Transparent 2D (`COLOR_BUILTIN_KICTIUM_STANDARD_2D`,
  `COLOR_BUILTIN_KICTIUM_TRANSPARENT_2D`) carry Altium Designer 21.7.2's 2D colors, written by
  `tools/reckless/kictium_2d_color_themes.py`, which also holds the layer mapping and the contrast table (`--table`);
  the ctest `kictium_2d_color_themes_are_current` fails when the JSON is stale. A preset is a theme plus object
  opacities (`ApplyViewPreset()`): Standard 2D is all 1.00, Transparent 2D tracks 0.85, vias and pads 0.80, zones 0.25,
  shapes 0.60 (`COMMON_SETTINGS::TransparentTwoDOpacities()`). The Appearance panel's View selector and View > 2D View
  Presets choose one. A new project opens with Transparent 2D's opacities (`GetNewProjectOpacities()`), a new
  configuration in its theme (`ApplyDefaultColorThemeOnce()`), and the retired `_builtin_altium_classic` reads as it
  (`COLOR_SETTINGS::MigratedThemeId`).
- **Through-hole pads and vias.** Both themes name a Multi-Layer color (`board.multi_layer`, Altium's #C0C0C0), in
  which a plated through-hole pad and a through via are drawn on every copper layer they reach
  (`PCB_RENDER_SETTINGS::HasMultiLayerColor()`). Their holes are Altium's hues darkened, each at least 3:1 against its
  ring and the via hole the darker (`ui_multi_layer_preset` checks the ratios).
- **Draw order** follows Altium's Layer Drawing Order (`StackDrawOrder()`, applied by
  `PCB_DRAW_PANEL_GAL::applyStackDrawOrder` in `SetTopLayer`): overlays, the active layer, the other copper from the
  viewing side, paste, mask, the rest. Its 16 classes (`LAYER_DRAWING_CLASS`) are reordered in Preferences > PCB
  Editor > Display Options (`display.layer_drawing_order`); `display.stack_draw_order` 0 keeps KiCad's order.
- **The layer tab bar** under the canvas (`PCB_LAYER_TAB_BAR`, its model `pcb_layer_tab_bar_model.cpp`): a swatch for
  the layer presets, then a tab per visible layer (`LayerTabOrder()`), the active one bold, following the Appearance
  panel. Layer Tabs options turn off the color boxes of the electrical (copper), mechanical (fabrication, courtyard,
  adhesive and user) or other layers' tabs and the bold name (`LayerTabGroup()`, `aui.layer_tab_*`); the active tab
  keeps its lighter background and underline. A tab's right-click menu is Altium's
  (`PCB_LAYER_TAB_BAR::showContextMenu`): Hide and Highlight the layer, Hide and Show Layers by set, Layer Stack
  Manager, Configure Drill Symbols, Layer Drawing Order, name lengths (`aui.layer_tab_name_length`), layer numbers and
  Flipped. View > Panels shows or hides it.
- **The heads-up display** (`pcb/widgets/pcb_heads_up_model.cpp`; a view item on `LAYER_GP_OVERLAY` in screen pixels):
  cursor, delta from the local origin, active layer, grid and snap, and the net and reference under the cursor,
  repainted only when a value changes. It adds the router's lines while routing (`HeadsUpRouteFromRouter`), the drag
  lines while the router slides a track, corner or via (`HeadsUpDragFromRouter`: what it holds, 45 degree or free
  angle, how it treats collisions, whether it can be put down, and the net's length as the drag has it; #514), the move
  lines while moving (`BuildHeadsUpMoveLines`), and a highlighted net's length and nodes. `Shift+H` shows it
  (`aui.heads_up_display`), `Shift+G` makes it follow the cursor, `Insert` zeroes the delta
  (`pcb.Control.resetHeadsUpDelta`). Board Insight's hover box is the same display beside a resting cursor, with the
  violations, net and component under it (`BuildHoverLines()`; `aui.hover_on`, `aui.hover_delay_ms` 500).
- **Grid and units.** `G` pops up the grid list at the cursor (`pcb.Control.showGridMenu`); the schematic keeps `G` and
  `Shift+G` as next and previous grid. `Ctrl+Shift+G` is the grid overrides and `Q` toggles units; the rest is in
  [Board shape, origin and grids](#board-shape).
- **Moving.** `M` `C` is Move Component (`EDIT_TOOL::MoveComponent`): it asks for a part, picks it up where clicked and
  dims the rest; one undo reverts. While moving footprints `N` cycles the net lines (`NET_LINE_CONNECT_MODE`),
  `Shift+Tab` carries the copper joining the parts (`ConnectingCopper()`), `R` cycles Ignore, Avoid and Push
  (`pcb/tools/pcb_move_placement.cpp`), `Shift+R` hands over to the router's footprint drag and back
  (`MOVE_HAND_OVER`; the drop is one undo step), `Ctrl` suspends snapping, `Ctrl+E` opens the sixteen snap toggles
  (Axes aligns the pick point with pads, vias and track ends: `pcb/tools/pcb_axis_alignment.cpp`), and `X`, `Y` mirror
  text and graphics. `J` `C`, `J` `N`, `J` `P`, `J` `S` jump to a component, net, pad or text without zooming
  (`pcb/tools/pcb_jump_targets.cpp`); `J` `A`, `J` `O` to (0, 0) and the grid origin.
- **On-line DRC** (Preferences > PCB Editor > Editing Options, `editing.online_drc`, off by default) checks what each
  commit changed, 150 ms after the last, for the rule kinds ticked Online; a run past 250 ms shows a cancelable box
  (`pcb/widgets/pcb_drc_run_box.h`).

<a id="routing"></a>

## Routing

The router's keys are bound to actions of the router tool (`pcb.InteractiveRouter.`), which `RunHotKey` prefers while
it is on the stack, so the global action holding a key idle keeps it. The table's router block and
`qa/tests/pcb/test_routing_keys_profile.cpp` are the full list.

- **In a route:** `Space` posture, `Shift+Space` corner mode (`SwitchRoundingToNext`), `Shift+R` conflict mode
  (`cycleRouterModeWhileRouting`, stored): Ignore obstacles, Walk around, Shove, Stop (Highlight collisions) and round
  again, the route in hand laid again at once (`PNS::CycleConflictMode`, `CONFLICT_MODE_CYCLE`; #515), `Backspace`
  undoes a segment, `Enter` clicks, `Tab` the size dialog, `9`
  continues from the other end, `Ctrl`+click attempts to finish (`isFinishClick`). `1` (`ToggleLookAhead`) flips
  look-ahead for the session: off, the owner's way, a click fixes everything up to the cursor
  (`PNS::ROUTING_SETTINGS::GetFixAllSegments`). `Shift+D` (`ToggleLoopRemoval`) flips the stored `remove_loops`.
- **Corner radius.** With the arc corner modes `,` and `.` shrink and grow the arcs' radius by 1 mil or 0.025 mm,
  and `<` and `>` (Shift with the two on a US layout; on others set the keys in Preferences) by ten times that
  (`CornerRadiusDecrease` and kin, `PNS::StepCornerRadius`; the steps are our choice, not seen in Altium). The rules
  are in [interactive-routing.md](interactive-routing.md), R15.
- **Widths and vias.** `3` and `4` step to the next track width and via size; `Shift+W` and `Shift+V` show the width
  and via lists at the cursor (`ShowTrackWidthMenu`, `ShowViaSizeMenu`), where the width's source is chosen: starting
  track (on unless the project says otherwise, `board.auto_track_width_mode`), net class or custom. `2` places a through
  via and stays on the layer, as Altium's does (`PlaceViaStayOnLayer`, `VIA_ACTION_FLAGS::STAY_ON_LAYER`); `Ctrl+L`
  (`SelLayerAndPlaceVia`) and numpad `+`, `-`, `*` continue on the other layer. With a via on the cursor `6` steps its
  type through those the layer change allows and `8` lists them at the cursor (`CycleViaType`, `ShowViaTypeMenu`;
  #528); idle they still route and tune a differential pair.
- **Layers.** Idle, `+` and `-` (numpad too) step through the visible layers in the tab bar's order
  (`layerNextVisible`, `SteppedVisibleLayer()`) and numpad `*` and `Shift+*` the copper layers; while routing `+` and
  `-` are `layerNext` and `layerPrev`, which insert a via.
- **Conflict modes.** Altium's Push and HugNPush are KiCad's Shove, Walkaround is Walk around, Ignore and Stop at
  first obstacle are Highlight collisions with and without "allow DRC violations". The router starts in Shove
  (the router's `mode` setting is `MODE_FOLLOWS_PROFILE`, `pcb/router/pns_routing_settings.cpp`) until a mode is
  chosen and stored.
- **Gauge, gloss, accordion, subnets.** `Shift+G` hides the net length for the session (`ToggleLengthGauge`),
  `Ctrl+Shift+G` steps the stored optimizer effort (`CycleGlossEffort`), `Shift+A` finishes the route and hands it to
  the length tuner (`StartAccordion`). `Shift+T` heads for the next nearest unconnected item of the net
  (`SwapTargetSubnet`, `PNS::TOPOLOGY::SetTargetRank`), and `Shift+C` turns that on and off. With no route running the
  toggles that have an idle meaning run it.
- **Differential pairs.** `Shift+B` steps the pair's dimensions (`CycleDiffPairSizes`), `Shift+6` its gap alone
  (`CycleDiffPairGap`). **Length tuning**, the drawing tool's: `,` and `.` amplitude, `3` and `4` spacing, `1` and `2`
  the corner radius in steps of ten points (`PNS::SteppedCornerRadiusPercentage`).
- **Keys given back.** The keys the router takes from idle editing (`Shift+R`, `Shift+W`, `Shift+V`, `Ctrl+L`, `9`,
  `6`, `8`) are bound again to their idle actions. Not given back: the footprint editor's `Ctrl+L` (library search) and
  KiCad's tuner keys `1` to `4`. Dragging a track uses `editing.track_drag_action`, 45-degree by default.

<a id="schematic"></a>

## Schematic

- **Keys.** In placement and move loops `Space` and `Shift+Space` rotate, `X` and `Y` mirror, `Tab` is properties;
  `Space` is the posture while wiring. `PgUp` and `PgDn` zoom at the cursor, `Ctrl+R` duplicates, `Ctrl+M` measures,
  `Shift+C` clears the highlight. `P` `R` places a hierarchical label (Altium's port) and `P` `C` a global label
  (Off-Sheet Connector); power ports are power symbols (`P` `O`).
- **Dragging.** A plain drag keeps wires attached, as the owner's Altium does with "Always Drag" on; `Ctrl`+drag does
  the other of Move and Drag (`SCH_SELECTION_TOOL::Main`), so `Ctrl` alone no longer adds to a box there
  (`SELECTION_TOOL::ctrlDragMayInvertDragAction`). A move that `Ctrl` started ignores the held key for snapping.
- **Sticky placement.** The symbol chooser's "Place repeated copies" starts checked; a wire tool started from the menu
  or a key stays active after a wire ends.
- **Net labels.** After the first label of a kind in a session, the next skips the dialog and takes the last text with
  its trailing number incremented by `drawing.repeat_label_increment` (`SCH_DRAWING_TOOLS::createNewLabel`); a wire's
  own net name wins; directive labels always open the dialog; `Tab` on the cursor opens it.
- **Nudge.** `Ctrl`+arrows move the selection a grid step, `Ctrl+Shift`+arrows ten (`common.Interactive.nudge*`,
  `SCH_MOVE_TOOL::Nudge`, `EDIT_TOOL::Nudge`), one undo step; schematic wires follow as in a drag.
- **Editing text in place.** `F2` on the one selected field, label, sheet pin or single-line text, or a slow second
  click on it (`IsSlowSecondClick()`), opens a borderless box over the text (`SCH_IN_PLACE_EDITOR`, its model
  `SCH_IN_PLACE_TEXT`). `Enter`, a click on the canvas or losing the focus commits through the dialogs' own
  conversions as one undo step; `Esc` abandons; a pan or zoom commits and closes it. `F2` on a single symbol edits its
  value (`SCH_IN_PLACE_TEXT::ValueFieldToEdit`). Multi-line text, text boxes and directive labels keep their dialog.
  `input.in_place_editing` gates it. The PCB editor has no in-place editing.

<a id="three-d-viewer"></a>

## 3D

- **Keys.** `3` (`common.Control.show3DViewer`) in the PCB editor swaps the Board tab's content for a docked 3D view
  (`PCB_VIEWER_TOOLS::Show3DViewer`, `ShowBoard3DInPlace`) and `2` (`pcb.Control.layoutMode2D`) swaps back, the camera
  kept; View > 3D Viewer (`V` `W`, `show3DViewerWindow`), and `3` in the footprint editor, open the separate window. `3`
  runs only with no command running: in the router it is the next width, in the tuner the spacing. In the viewer
  (`3DViewer.`): `2` raises the editor (`showPcbEditor`), `0` top, `9` a quarter turn about Z
  (`CAMERA::QuarterTurnAboutZ()`), `8` isometric (`CAMERA::IsometricRotation()`), `Ctrl+F` flips, `PgUp`, `PgDn` zoom.
- **Camera and refresh.** Closing the separate viewer hides it, so the camera survives; it is destroyed with the editor
  or project. Live refresh is on (`pcb_display.live_3d_refresh_mode`).
- **Mouse.** Left-drag and `Shift`+right-drag orbit; right and middle pan by their settings (`Camera3DDragMode()`, from
  `HIDPI_GL_3D_CANVAS::OnMouseMoveCamera`). A right press that moved is a drag, so no context menu follows a pan.
- **The docked view** holds its GL context only while drawing. A click on a footprint selects it and cross-probes the
  schematic; a part selected in 2D is drawn highlighted.
- **Extruded bodies.** A footprint keeps, draws and exports extruded 3D bodies (`PCB_3D_BODY`), and the Altium
  importer makes them from Altium's.

<a id="document-tabs"></a>

## Document tabs and the Stackup tab

Each editor window has a strip of tabs (`EDITOR_TABS_PANEL`); the schematic and the board keep their own windows.

- **PCB editor.** The Board is the first tab, its title and modified mark the frame's; closing it closes the frame. A
  tab is a `PCB_DOCUMENT` in a `PCB_DOCUMENT_HOST`. `Ctrl+Tab` steps through the documents, most recent first, and
  `Ctrl+F4` closes one (`PCB_EDIT_FRAME`'s key hook; menu key equivalents on macOS). A tool raises the Board tab.
- **The Stackup tab.** `D` `K`, and the layer tab menu, open a tab holding `PANEL_LAYER_STACK_MANAGER`
  (`pcb/widgets/pcb_document_stackup.cpp`): Apply writes its edits, Save applies and saves, closing with edits asks.
  See [`layer-stack-manager.md`](layer-stack-manager.md).
- **Schematic sheet tabs** (`SCH_SHEET_TAB_SET`): one per open sheet, the root first and always. Every route into a
  sheet ends in `SCH_EDIT_FRAME::DisplayCurrentSheet()`, which raises its tab; closing the root's closes the schematic.
- **``Ctrl+` ``** opens the layer-preset switcher and cycles it (`EDA_VIEW_SWITCHER`).

<a id="panels-and-toolbars"></a>

## Panels, toolbars and Properties

- **Drawing toolbars** follow Altium's Active Bar, each group one button whose menu lists its actions
  (`DefaultToolbarConfig` in `pcb/toolbars_pcb_editor.cpp`, `sch/toolbars_sch_editor.cpp`); a customized toolbar still
  replaces them. `qa/tests/pcb/test_pcb_toolbar.cpp` asserts that every action of KiCad's PCB toolbar is there.
- **Panel keys:** `F11` Properties, `F12` the selection filter (`common.Control.showSelectionFilter`), `Shift+F12`
  Search, `F4` hides and shows every panel (`toggleAllPanes`), `Shift+F5` the focus to the panel last used and back
  (`switchPanelFocus`), `Alt+F5` full screen. A layout built from scratch docks Properties on the right.
- **Properties with nothing selected** is a document mode of `PROPERTIES_PANEL`: rows (`DOCUMENT_PROPERTY`) whose
  getters and setters close over the real settings, so the panel edits what the toolbars and Preferences edit. The PCB
  editor's are `BuildPcbDocumentProperties()` (Selection Filter, Snap Options, Board Information, Grid, Other), the
  schematic's `BuildSchDocumentProperties()` (Selection Filter, General, Page Options).

<a id="find-similar"></a>

### Find Similar Objects

`Shift+F` or `E` `N` (`DIALOG_FIND_SIMILAR`, `include/find_similar.h`) asks for a template object; the right-click
entry takes the one clicked. Its rows are the template's `PROPERTY_MANAGER` properties and kind, each Any, Same or
Different, grouped as Kind, Graphical and Object Specific (`FIND_SIMILAR::GroupFor`). Create Expression writes the rows
as one query in the custom-rules language; the PCB editor's display is Normal, Mask (the rest at 5 %) or Dim (35 %),
the selection memories' mask (`SELECTION_TOOL::DimAllBut()`), which `Shift+C` clears. With many objects selected the
Properties header reads "Footprint / Footprints (and 12 more)" or "13 objects selected", and a differing value `*`.

<a id="mapping-tables"></a>

## Keys: where the tables are

The key table is `common/interaction/default.hotkeys`, with what is left out and why in its header. The menu trees,
which are also the key sequences, are `sch/interaction/sch_menus.cpp`, `symbol_menus.cpp`,
`pcb/interaction/pcb_menus.cpp`, `footprint_menus.cpp` and `gbr/gerbview_menus.cpp`, and the right-click trees
`sch_context_menu.cpp` and `pcb_context_menu.cpp` beside them. Those files are the truth. The tables they were made
from, Altium's sequences and keys as read, are in
[`altium-style-history.md#mapping-tables-history`](altium-style-history.md#mapping-tables-history).

## Design features

<a id="engineering-change-orders"></a>

### Engineering change orders

Both directions of annotation end in Altium's Engineering Change Order dialog (`DIALOG_CHANGE_ORDER`) over a list of
changes (`ECO_CHANGE_ORDER`, `include/eco/eco_change_order.h`). The updater (`BOARD_NETLIST_UPDATER` to the PCB,
`BACK_ANNOTATE` to the schematic) runs dry and proposes each change; run for real it makes exactly the enabled rows.
Unmatched footprints and symbols are rows that cannot be enabled. Each execution appends a line per change to
`<project> SCH ECO <date> <time>.LOG` or the `PCB ECO` one in the project folder.

<a id="selection-memories"></a>

### Selection memories

`SELECTION_MEMORY` (`include/selection_memory.h`), kept by `SELECTION_TOOL`. `Ctrl+1` to `8` store the selection,
`Alt+1` to `8` recall it as the panel's options say, `Ctrl+Shift+1` to `8` apply it (a recall that never clears),
`Alt+Shift+1` to `8` add it, and `Ctrl+Q` shows the panel (`DIALOG_SELECTION_MEMORY`: Store, Clear, Apply, Recall and
Lock per memory; Mask, Select, Zoom and Clear Existing). A memory holds `KIID`s, resolved on recall
(`BOARD::ResolveItem`, `SCHEMATIC::ResolveItem`); one that no longer exists is dropped. Quit is `Ctrl+Shift+Q`
(`EDA_BASE_FRAME::initExitKey`).

<a id="measuring"></a>

### Measuring and Board Information

The PCB editor's Reports menu. Measure Distance (`Ctrl+M`, `R` `M`; `BOARD_MEASURE_TOOL::MeasureDistance`,
`pcb/tools/pcb_measure_model.cpp`) measures between two points until right-click or `Esc`; Measure Primitives (`R`
`P`) and Measure Selected Objects (`R` `S`) give the design rule checker's clearance. Each leaves tags
(`PCB_MEASURE_TAGS`) until `Shift+C`. Netlist Status (`R` `N`, `pcb/tools/pcb_netlist_status.cpp`) lists each net's
routed length and what is left; Board Information (`R` `B`, `pcb/tools/pcb_board_report.cpp`) is a checklist report of
the board, from specifications to stackup thicknesses, its rule violations as of the last DRC run.

<a id="cross-probe"></a>

### Cross Probe and Cross Select Mode

Preferences > Common > Navigation (`PANEL_NAVIGATION_SETTINGS`, `navigation.*` in the common settings) holds Altium's
navigation options: zooming and dimming when probing, and Cross Select Mode with its Dimming, Zooming, Reposition and
Focus document options and the kinds it sends. Cross Probe (`T` `C`) takes clicks on objects until right-click or
`Esc` and sends each as a `SyncSelection` of context `SSC_CROSS_PROBE`; the other editor selects it, zooms
(`EDA_DRAW_FRAME::ZoomToNavigationBox`) and dims the rest (`SELECTION_TOOL::DimAllBut`) until `Shift+C`. Cross Select
Mode (`Shift+Ctrl+X`, `common.Control.crossSelectMode`) is off by default; while on, every selection change is sent
and the receiver selects at once (`PlanSelectionSync()`, `include/navigation.h`). `Ctrl+Shift+Y` toggles Reposition.

<a id="board-shape"></a>

### Board shape, origin and grids

In the PCB editor. The board shape is the graphics on Edge.Cuts (`pcb/tools/pcb_board_shape.cpp`): Define from
Selected Objects (`D` `S` `D`) moves the closed selected shapes there and removes the others, Define Board Cutout
(`D` `S` `C`) adds a hole, Create Primitives From Board Shape (`D` `S` `P`) copies the outline to a user layer, each one
undo step. Set Origin (`E` `O` `S`) sets the grid origin and switches the display origin to it; Reset (`E` `O` `R`)
puts it at (0, 0). The `G` list offers the frame's grids among Altium's seven mil and seven millimeter steps, Grid
Properties, Grid Overrides and Snap Grid X and Y, which set one axis of the grid (`SetSnapGridStep()`,
`pcb/tools/pcb_snap_grid.cpp`, making or rewriting a `Global Board Snap Grid`). `Ctrl+G` is the Cartesian Grid Editor
(`pcb/dialogs/dialog_cartesian_grid_editor.cpp`): steps, style, color and the major-line multiplier,
`grid.major_multiplier`, 10 by default. **Board Planning Mode** (`1`, back with `2`; `pcb/tools/pcb_planning_mode.cpp`)
shows only the mechanical layers (`PlanningModeLayers()`), draws the board as one region with the objects as ghosts
(`PCB_PLANNING_ITEM`), colored by luminance contrast, and puts Redefine (`D` `R`), Edit (`D` `D`) and Move Board Shape
(`D` `M`) on the Design menu while on (`PlanningModeActive()`).

### Polygon pours

In the PCB editor. Placing a pour (`P` `G`) starts its outline at once with no dialog; `Esc` and a right-click close
it from the corners placed and placement stays active; `Tab` pauses it (see
[In-command keys and the mouse](#in-command-keys)). A cutout (`P` `Y`) is a rule area on the current layer that keeps
pours out (`MakePourCutoutSettings()`, `pcb/zone_pour_state.h`), drawn as a dashed outline. Preferences > PCB Editor >
Editing Options has Altium's two Polygon Rebuild options, both off by default (`editing.repour_after_modification`,
`editing.repour_dependent_polygons`); what they repour after an edit is `PoursToRepourAfterEdit()`, where a dependent
pour is one on a layer of the changed item whose bounding box meets it.

## The library editors

<a id="footprint-editor"></a>

### The footprint editor

Altium's PcbLib menu bar (`FootprintMenuBar()`, `pcb/interaction/footprint_menus.cpp`): File, Edit, View, Project,
Place, Tools, Reports, Window and Help, with the PCB editor's letters wherever an entry is the same and its sequence
roots. Tools adds New Blank Footprint (`T` `N`), the IPC wizard (`T` `Z`) and its batch generator (`T` `H`), Remove
Footprint (`T` `M`), Footprint Properties (`T` `R`), Manage 3D Bodies (`T` `B`, the properties dialog on its 3D Models
tab; `P` `B` too) and Update PCB With Current and All Footprints (`T` `U`, `T` `A`, which open Update Footprints from
Library on the board). The **PCB Library panel** (`pcb/widgets/panel_pcb_library.cpp`, its lists in
`pcb_library_model.cpp`), on the left and in View > Panels, follows the library of the footprint worked on: a mask
with Normal and Mask modes and Magnify; the footprints with their pads and primitives, Place, Add, Delete and Edit; the
open footprint's primitives under Altium's names, which Select, Zoom and Clear Existing act on; and
`FOOTPRINT_PREVIEW_WIDGET`. It is told when its library or footprint may have changed and reads nothing on a timer.

<a id="ipc-footprint-wizard"></a>

### The IPC Compliant Footprint Wizard

Tools, `T` `Z` (`ModuleEditor.ipcFootprintWizard`; `DIALOG_IPC_FOOTPRINT_WIZARD`, `pcb/dialogs/`) makes a land pattern
from a package's dimensions:

- **Pages.** A welcome; the component type (chip resistors and capacitors 0201 to 2512, SOIC/SOP, QFN/DFN with or
  without an exposed pad, QFP) with a picture of the family; each toleranced dimension's minimum and maximum in
  millimeters beside a picture whose letters name them; the density level (Least, Nominal, Most), the fabrication and
  placement tolerances, an optional courtyard excess and the name; a preview, whose Finish adds the footprint to the
  open library.
- **The model** (`pcb/ipc_land_pattern/ipc_land_pattern.cpp`, no board and no window) is IPC-7351B's solder fillet
  model: `Zmax = Lmin + 2 Jt + sqrt( CL^2 + F^2 + P^2 )`, `Gmin = Smax - 2 Jh - sqrt( CS^2 + F^2 + P^2 )`,
  `Xmax = Wmin + 2 Js + sqrt( CW^2 + F^2 + P^2 )`, with `S = L - 2 T` given the standard's root-sum-square tolerance,
  the fillet goals and courtyard excess from IPC-7351B's tables for the lead style, and Z, G and X rounded, halves up,
  to the style's grid (0.05 mm; 0.02 mm for chips below 0603). A land is `(Z - G) / 2` long, centered at
  `(Z + G) / 4`; an exposed pad moves the heel back to 0.2 mm from it. KiCad has no IPC-7351 calculator of its own.
- **The footprint** (`ipc_footprint_builder.cpp`): roundrect pads (a quarter of the short side, at most 0.25 mm); an
  exposed pad's paste split into a grid at 65 % coverage; the courtyard (0.05 mm) round body and pads with the excess,
  on a 0.01 mm grid; the fabrication outline (0.1 mm) with a pin 1 bevel; the silkscreen (0.12 mm) clear of the pads,
  and a pin 1 dot. The name is the KiCad library's style (`R_0603_1608Metric`, `SOIC-8_3.9x4.9mm_P1.27mm`,
  `QFN-32-1EP_5x5mm_P0.5mm_EP3.1x3.1mm`, `LQFP-48_7x7mm_P0.5mm`), with `_Least` or `_Most` at the other levels.
- **Checked against the library.** The tests build 15 chips, an SOIC-8, a QFN-32 and an LQFP-48 from the KiCad
  footprint generator's data and match every pad of the official footprints (`qa/data/pcb/ipc_land_patterns`) in
  position and size, to the nanometer, and the courtyard's size; the silkscreen and pin 1 marker are this code's own.
- **The batch generator** (Tools, `T` `H`, `ModuleEditor.ipcFootprintBatchGenerator`; `DIALOG_IPC_BATCH_GENERATOR`)
  makes one footprint per row of a CSV file as the wizard would, into the library selected in the Libraries panel,
  listing what each row makes or why it cannot and asking once whether to replace names already there. The reader is
  `ReadIpcBatch()` (`pcb/ipc_land_pattern/ipc_batch.cpp`); every row passes the wizard's `Validate()`. Blank lines and
  `#` comments are skipped; the first other line names the columns, in any order, matched exactly (`e` and `E`
  differ); fields may be quoted, `""` for a quote; numbers are millimeters in the C form whatever the locale; a
  toleranced dimension is `<letter>_min` and `<letter>_max`. Columns: `Family` (`Chip`, `SOIC`, `QFN`, `QFP`;
  required), `Name`, `Density`, `F`, `P`, `Courtyard`; for chips `Type` (`R`, `C`), `Imperial`, `Metric`, `L`, `W`,
  `T`; for the rest `Package`, `Pins` (SOIC, per side) or `PinsAcross` and `PinsDown`, `e`, `D`, `E1`, `E` (SOIC, QFP),
  `D1` (QFP), `L`, `b`, and a QFN's `EP`, `D2`, `E2`. A row is skipped, with the reason, if a column it needs is
  missing, a value is not a number, a minimum exceeds its maximum, the wizard refuses it, or an earlier row has its
  name. `qa/data/pcb/ipc_batch/sample.csv` is an example; its first four rows are the wizard's defaults, which the
  tests compare pad by pad (`IpcBatch`).

<a id="symbol-editor"></a>

### The symbol editor

Altium's SchLib menu bar (`SymbolMenuBar()`, `sch/interaction/symbol_menus.cpp`; the sequences through
`SYMBOL_EDIT_FRAME::GetKeySequenceSpec`): File, Edit, View, Project, Place, Tools, Reports, Window and Help, and the
schematic editor's key-only zoom popup (`Z`). The roots are the schematic editor's except Align, Jump, Design and
Options. The letters are Altium's as recorded; a submenu whose letter is not in its label says it (`DeSelect (&X)`,
`Panels (&K)`), and entries Altium lacks take letters it leaves free. The tree's rows are typed into the engine by
`qa/tests/sch/test_symbol_menu_tree.cpp`, and nothing of KiCad's own bar is lost.

- **Place** is flat, in Altium's order: Pin, Arc, Full Circle, Elliptical Arc, Ellipse, Line, Rectangle, Round
  Rectangle (`drawRoundRectangle`: corners of 50 mils, or half the shorter side), Polygon, Bezier, Text String, Text
  Frame, then Symbol Anchor.
- **Tools:** New, Remove, Copy and Move Component; Symbol Wizard; New and Remove Part; Mode; Model Manager; Update
  Schematics; KiCad's Derive, Duplicate, Rename, Flatten and Add to Schematic; Document Options; Preferences.
  - *New Part* adds an empty unit after the last; *Remove Part* removes the unit shown (`LIB_SYMBOL::RemoveUnit`), the
    later units moving down. Both refuse a derived symbol, and Remove Part the only unit.
  - *Copy* and *Move Component* (`SYMBOL_EDIT_FRAME::CopySymbolToLibrary`) choose a library in Altium's Destination
    Library dialog (`dialog_destination_library`, the writable libraries but the symbol's own:
    `DestinationLibraries()`). Move asks first (`MoveComponentPrompt()`), copies, saves the destination and only then
    removes the source; a symbol others derive from is not moved.
  - *Mode* is KiCad's body styles: Previous, Next, Rename, Add, Remove, then the styles, the one shown checked.
  - *Model Manager* (`dialog_model_manager`) lists the library's symbols under a mask and the chosen one's models on
    the Editor pane's panel; *Symbol Wizard* (`dialog_symbol_wizard`, `symbol_wizard_model`) makes a symbol from a pin
    count and a layout; *Update Schematics* opens the schematic editor's Update Symbols from Library on the symbol.
  - *Document Options* shows the Properties panel as Library Options (`SYMBOL_EDIT_FRAME::ShowLibraryOptions`): the
    schematic's document rows without the page, and Show hidden pins and fields.
- **Reports:** Component Rule Check (`R` `R`, the symbol checker, where Altium has it), Show Datasheet (`R` `D`, and
  `D` alone, the Design root's letter lent to it: #key-sequences).
- **The SCH Library panel** (`sch/widgets/panel_sch_library.cpp`, its list in `sch_library_model.cpp`), left and in
  View > Panels (`V` `K` `S`): the symbols of the library worked on, Design Item ID and Description, sortable
  (`SortSchLibraryRows()`), under a mask box (`SchLibraryRowMatchesMask()`: `*` and `?` match the whole name, other text
  anywhere in it, case ignored). Place puts the symbol into the schematic, opening one if none is
  (`SchLibraryPlaceSchematic()`); Add, Delete (after Altium's Confirm) and Edit. It follows the editor's requests
  (`RequestPanelsFollow`), never a timer.
- **The Editor pane** (`sch/widgets/panel_symbol_models.cpp`, its list `symbol_model_list.cpp`), under the canvas
  (`V` `K` `E`): the symbol's models, its footprint and its simulation model, with Model, Type, Location and
  Description (`SymbolModelRows()`). A KiCad symbol carries one footprint, so Add Footprint on a symbol that has one
  replaces it; Remove and Edit act on the chosen row. The preview shows the footprint in 3D with a toggle to 2D.
- **Origin lines.** The symbol editor already draws the origin as two lines across the canvas, as Altium's does.

<a id="update-from-pcb-libraries"></a>

### Update From PCB Libraries

In the PCB editor's Tools menu, `T` `L` (KiCad's Update Footprints from Library stays on `T` `Y`). Each board footprint
is compared with its library footprint primitive by primitive (`pcb/footprint_library_diff.cpp`), texts aside, after
an options dialog of the layers to include (`dialog_update_from_pcb_libraries_options`, `UsedBoardLayers()`). The
comparison window (`dialog_update_from_pcb_libraries`) lists the parts with Match and Update, and the differences of
the chosen one, both copies laid over each other. Accept Changes opens the Engineering Change Order with a Change
Physical Footprints group; Execute asks which primitives and pad attributes to update, and pads and 3D models always
come from the library while texts keep their positions (`pcb/update_from_libraries_apply.cpp`). A footprint that
cannot be read is a mismatch.

<a id="undo-redo"></a>

## Undo and redo

One `Ctrl+Z` undoes each of these as a whole, and `Ctrl+Y` redoes it: a component move, an interactive route from the
first click to its end (the router commits once, in `LINE_PLACER::CommitPlacement`), a Repour All, a pour placement, a
re-annotation and a component placement. The Edit menu says plain "Undo" and "Redo", and "Nothing to Redo" when redo
is grayed (`EDA_BASE_FRAME`). A new action after an undo clears the redo list, as in KiCad and as Altium does: checked
in Altium Designer 21.7.2 on Windows on 2026-12-13, an undo enabled Redo and the next action grayed it again (#300).

<a id="testing"></a>

## Testing

- **Unit tests, no GUI.** `qa_common` has the sequence engine (`test_key_sequence.cpp`, `test_key_sequence_rows.cpp`),
  `MENU_DEF` (`test_menu_def.cpp`), the hotkey layer and its registered names (`test_hotkey_defaults.cpp`,
  `test_hotkey_defaults_actions.cpp`), and the schematic, in-place, 3D drag and view decisions. The PCB, schematic and
  Gerber QA have every menu and right-click tree (`test_*_menu_tree.cpp`, `test_*_context_menu.cpp`), the routing
  keys, the heads-up display, the draw order, the layer tab bar and the toolbar.
- **UI cases.** `qa/tests/ui/` drives the built editors in a private Xvfb display; `ctest -L ui` on Linux.
  [`manual-ui-checklist.md`](manual-ui-checklist.md) is what a person checks.
- **Checks on the sources.** `reckless_design_note_citations` and its self-test, and
  `kictium_2d_color_themes_are_current`.
- **What only a person sees.** Fast typing on GTK, where a dropped second key of a sequence shows. A text control
  must never fire a sequence (the dispatcher ignores keys while one has the focus, and the in-place editor keeps that
  true), and a key that means one thing idle and another in a command needs a check both ways.

<a id="not-built"></a>

## Not built

Each is a decision recorded in its issue, or a backlog issue.

- `Ctrl+Space` flipping the corner of wires being dragged: the drag keeps no posture to flip (#184).
- `5`, the differential pair's via pattern: KiCad's router has nothing to cycle (#218).
- Growing the accordion from the live end of an unfinished route; `Shift+A` hands over instead (#218).
- The live DRC count while an object is dragged (#205); Altium's Guides snap (#295).
- Board regions: Create Board Region, Slice Board Region and Define Board Shape from a 3D body (#292).
- The Cartesian Grid Editor's links and the Grid and Guide Manager tables (#292).
- Drawing pour clearances in the board color: it hides the copper below and costs load time (#199).
- Split, tile and open a document in a new window (#643); the schematic's Up/Down Hierarchy, `T` `H` (#645).
- Several footprint models on one symbol: see [`symbol-footprint-models.md`](symbol-footprint-models.md) (#303).
- The heads-up display does not reflect polar coordinates, and does not refresh when the board changes under a still
  cursor until the next move.
