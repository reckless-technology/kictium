# UI smoke suite

A small suite that starts the real editors (the PCB editor, the schematic editor) from the build tree in a private Xvfb
display, drives them with `xdotool`, and checks what they show: state where it can be read without pixels (the window
title, a saved file, the settings), and screenshots compared with stored references where it cannot. It is written for
the Altium-style behavior Kictium has (`docs/reckless/altium-style.md`), so that a regression in it shows up in the next
pull request instead of in a hand check. It runs in `ctest` on Linux.

```sh
ctest --test-dir build/clang20 -L ui -j 8                  # the suite, eight cases at a time (see "Running in parallel")
ctest --test-dir build/clang20 -L ui                       # the same, one case at a time
ctest --test-dir build/clang20 -L ui -R ui_layer_tab_bar   # one case
KICAD_UI_UPDATE_REFERENCES=1 ctest --test-dir build/clang20 -L ui   # rewrite the reference pictures
```

A plain `ctest` runs it too. The editors must be built (`ninja` builds them with the rest of the tree); a case that
cannot find them skips.

## What it needs

`Xvfb`, `xdotool` and ImageMagick (`import`, `compare`, `convert`), and Python 3. On Debian or Ubuntu:
`apt install xvfb xdotool imagemagick`. When any of them is missing, or the platform is not Linux, every case exits
with code 77, which `ctest` reports as **skipped** (`SKIP_RETURN_CODE`), so a machine without them still passes.
`ui_footprint_editor_paste` also needs `xclip`, and is skipped alone without it.
The cases that close or raise a window (`close_window`, and `raise_window`, which `wait_for_window` calls) also need
python-xlib, which `qa/tests/requirements.txt` installs.
CI sets `KICAD_UI_NO_SKIP=1`, which turns a skip into a failure: on the gate, a case that cannot run has not passed
(#821).

## How a case runs (what makes it deterministic)

- **Its own display.** The case starts `Xvfb -displayfd` (1600x1000x24, so the server picks a free display number)
  and kills exactly that pid, and the editor's pid, in a cleanup that always runs. It never uses the real display
  (`DISPLAY` and `WAYLAND_DISPLAY` are not passed on) and never kills by name. There is no window manager: windows
  sit where their settings put them.
- **Software OpenGL** (`LIBGL_ALWAYS_SOFTWARE`, llvmpipe, Mesa's GLX even where a vendor driver is installed).
- **A scratch home.** `HOME`, the XDG directories, `KICAD_CONFIG_HOME`, `KICAD_DOCUMENTS_HOME` and
  `KICAD_CACHE_HOME` are all in a scratch folder of the case's own that is deleted afterwards. A fixed
  `kicad_common.json` turns the first-run questions off, empty global library tables stop the first-run wizard, and
  the editor's own settings file fixes the window at 1600x1000 at the origin.
  Fixed locale and language (`C.UTF-8`, English).
- **The same fonts and chrome on every machine.** fontconfig is given a configuration of the harness's own
  (`FONTCONFIG_FILE`): it lists only the house fonts in `resources/fonts/house` (no system font), maps the fixed-width
  family names onto Monaspace Xenon, falls back to Noto Serif for any other family, and fixes antialiasing, hinting
  and the subpixel order. GTK reads a `settings.ini` under the scratch `XDG_CONFIG_HOME` that pins the Adwaita theme
  and icons, the interface font (Noto Serif 10), the Xft settings and the DPI, and turns off animations and the text
  cursor's blink, so the menu bar, the combo boxes and the menus draw the same pixels on any machine.
  It also sets GTK's double-click time to 1.5 s (#1223): under load the two presses of a double click arrived more than
  its own 400 ms apart. So that two clicks on one place stay two clicks, `click`, `double_click` and `drag` first wait
  that time out when the press before was at the same place (twice it after a double click, for a triple one). A case
  which sends its own presses through `xdotool` must see to that itself.
- **A copy of a demo project**, never the original: `demos/pic_programmer`. The fixed view comes from zoom-to-fit
  (the toolbar button, since Home pans to the cursor) after the "older version" bar is closed, so a
  click at a fixed position lands on the same object every time.
- **Waits on conditions.** The editor's window by title and size, the screen being the same over three captures
  half a second apart, a window appearing or going away, a title changing (`*` for modified). A sleep that stands in
  for one of these is a bug; the sleeps that are left, and why, are listed under "Timing waits" below.
  A panel can fill in a moment after the canvas has stopped moving, which is why one equal pair of captures is not
  enough.
- **Input the editor has not read yet.** The pointer's moves and the keys wait in the editor's connection to the
  X server until it reads them, and a starved editor on a loaded machine has used almost no processor time while they
  wait, so processor time alone cannot say it has caught up. `wait_idle`, `wait_editor_quiet` and `wait_input_handled`
  also ask `ss` for the bytes the editor has not read, and `carry` and `drag` wait for the editor between the steps of
  a path and (a drag) before the button is released: the editor asks the X server whether the button is still down
  when it handles a move, so a release that comes first turns a drag into a click, and a right drag into a context
  menu. Without `ss` these waits fall back to processor time. To prompt a redraw at the same place, use `wiggle`, which
  waits for the editor after each of its two moves: two moves sent together can be read as one batch with no net
  motion, so the editor emits no motion event and nothing that follows a motion (a snap to a pad) happens.
- **The house fonts as built.** The editors run from the build tree and read its fonts.

## Running in parallel

`ctest -L ui -j N` runs N cases side by side (since #590; before it a `RESOURCE_LOCK` ran them one at a time). A case
shares nothing with another:

- **The display**: each case starts its own Xvfb, so no outer `xvfb-run` is needed (`env -u DISPLAY ctest ...` is
  enough). The servers' starts alone go one at a time, under a lock file in the temporary directory, because two
  servers started in the same instant can pick the same display number.
- **Files**: `HOME`, the XDG directories, `KICAD_CONFIG_HOME`, `KICAD_DOCUMENTS_HOME`, `KICAD_CACHE_HOME` and `TMPDIR`
  are all inside the case's own scratch directory, and so is its copy of the demo project (and of the build tree's
  root, for the cases that stage one). The editors' and Xvfb's logs are in a second scratch directory of the case's,
  on `/dev/shm` where the machine has one (#998): the editor traces from its interface thread, and a disk busy with
  another job's writes can hold a write for seconds. Nothing is written to the source tree or the build tree except
  the pictures and logs of a failure, in `<build>/qa/tests/ui/output/`, named for the case (each case has a name of
  its own).
- **Where the scratch folders are** (#1223): in `eda-ui-cases` under the user's cache folder (`$XDG_CACHE_HOME`, or
  `~/.cache`), never in the temporary folder. A case which types a full path makes the file chooser list and sort
  every folder along it while the editor waits, so none of them may be one that others fill, and the build tree is
  no place either: the editors would find the source's git repository from a project inside it. A case removes its
  folder when it ends. One that was killed outright leaves it behind, and the next case to start removes it: a live
  case holds a lock on its folder.
- **Ports and sockets**: Xvfb listens on a Unix socket of its own (`-nolisten tcp`), and no case opens a port. No
  session bus either: `DBUS_SESSION_BUS_ADDRESS` names a socket that does not exist, so GTK launches no `dbus-daemon`
  that would outlive the case.

A new case must keep to this: no fixed path in `/tmp` or the home directory, no fixed port, no file in the source or
build tree, and a name of its own (`ctest -N` lists them; a script run twice with different string arguments gets the
arguments in its name). Where sharing is the point, give the tests a `RESOURCE_LOCK` in `CMakeLists.txt`.

A case that asserts how long something takes (the pointer's waits in `case_online_drc.py` and `case_history_save.py`)
runs alone: `RUN_SERIAL` in `CMakeLists.txt` (#608). Beside other cases its limit measures the neighbors' load, not the
editor. A new timing case gets the same property.

`RUN_SERIAL` keeps other cases off the machine and cannot keep other jobs off it, which two runners on one machine put
there (#697): a limit in wall-clock time then measures the neighbor's share of the processors. These cases judge what
the editor did itself:

- **A wait is taken less the time spent waiting for a processor.** `SchedulingDelay` in the harness reads, every two
  milliseconds, the time the editor's interface thread, the X server's loop and the sender of the moves have spent
  runnable and not running (`/proc/<pid>/task/<pid>/schedstat`), and `between()` gives the share that fell in a move's
  wait. A thread that computes, or blocks on a lock or a sleep, accrues none of it, so a hold of the interface thread
  stays in the wait that is judged. `unexplained()` also takes off the longest delay any one of the editor's other
  threads accrued (the canvas is drawn by eight software-rasterizer threads, and the interface thread waits for the
  slowest of them), but never more than leaves the time the interface thread itself ran, so its own work is not hidden. Where the
  kernel gives no such file nothing is taken off. Both figures are printed.
- **A wait for a page from the disk is taken off too** in `ui_history_save` (#998). When another job has pushed a page
  of the editor's out of memory, the next use of it stops the thread until the disk has read it back, for 100 ms and
  more beside a build. `ThreadStates.page_wait_between()` counts the time between samples which find the interface
  thread asleep uninterruptibly outside any system call, where its major faults went up over them. A file the editor
  reads or syncs, a lock and a sleep are not that, and stay in the wait that is judged.
- **Moves are sent to the editor's pace** where the editor's idle work is part of the case (`ui_history_save`): the
  next move goes five milliseconds after the last was handled. The editor's slices of the kept text run only when no
  input waits, and a busy machine makes a move cost it more than a fixed clock allows, so moves sent on a clock queue up
  and the text does not catch up while they last (every wait is then the queue's depth). The moves go on until the save
  has handed over a snapshot and three seconds more, at least twelve seconds and at most two minutes.
- **An undo is judged by when the editor makes it**, not by when the screen shows it (`ui_online_drc_drop_undo`): the
  editor's trace stamps the undo's commit reaching the on-line check on the clock of the sender, and how long the
  screen took after that holds the processes that capture it and the check's own run, so it is reported only.
- **The router's wall-clock limits are lifted** for every case (`write_settings` in the harness): the time budget of a
  whole move (1 s) and the walk-around's and the topology's timeouts (`PNSProcessClusterTimeout` and
  `FollowBranchTimeoutMs` in a `kicad_advanced` file, at their maximums), as the PNS frame benchmark's
  `--no-time-limits` does. The budget is `shove_time_limit` under `tools.pns` in the board editor's `pcbnew.json`, which
  is written whichever editor a case starts; there is no `pns.json`. The `ui_route_escape` cases read back from the
  router's trace (`WXTRACE=KICAD_PNS_LIMITS`) that its steps had the lifted limit (#1151). A drag or a route that ran
  out of its budget on a busy machine came out differently from one that did not, and a case that pictures the result
  (`ui_move_reroute_drag`'s `followed_board`) failed with it (#697).
- **The long press is lifted** for every case (`DisambiguationTime`, 10 s, in the same `kicad_advanced` file). A left
  press starts the editor's 500 ms long-press timer, and `drag` waits for a quiet editor before its first move, which
  takes longer than that on a loaded machine: the editor then selected what lay under the press, and a box begun
  outside an entered group left the group and selected it whole (#1223).
- **The PCB editor checks its kept history text after every edit** (`HistoryTextCheckEachEdit` in the same
  `kicad_advanced` file): each time the text it keeps for the local history has caught up with a change, it compares it
  with a fresh format of the whole board, and prints a line to its log on a difference. `run_case` fails a case whose
  editor printed one, quoting it (#897), so every case's real edits check that no change reaches the file without
  telling the history text. `check_history_text_scan.py` (the `ui_history_text_scan` test) checks that scan. The check
  formats the whole board on the interface thread, so a case that times that thread sets
  `session.is_history_text_checked = False` before it starts an editor, with its reason: `ui_history_save` does, and
  `ui_online_drc_whole_board`, whose large board made a move wait 1.5 s with the check on.

How many at once: a case is mostly waiting (the wait for a screen to hold still polls twice a second) with bursts of
work in the editor and in software OpenGL, so about one case per hardware thread keeps a machine busy without starving
the editors, and every wait is a condition with a minute at least to meet it. CI uses 8, the figure measured clean.

## Checking

`UiSession.check_picture( name, region )` captures a region of the screen (a screenshot of the Xvfb framebuffer, so
popup menus and GL canvases are included), compares it with `references/<case>.<name>.png` using
`compare -metric AE -fuzz <n>%`, and fails when more than `threshold` pixels differ. Each call can pass `fuzz`,
`threshold` and `masks` (rectangles painted black on both pictures first, for a clock or a version string). On a
failure the actual picture, a diff picture and the editor's log are left in
`<build>/qa/tests/ui/output/`, and their paths are printed.

A picture that differs, or has no reference, does not stop the case: a capture changes nothing on the screen, so the
case goes on, and fails at its end with a list of every such picture. One run therefore shows every picture a change
moves. Any other failure (a timeout, a `check`) still ends the case at once.

A picture that depends on the GL driver (the 3D viewer) is compared with another taken in the same run, never with a
stored one.

References are PNGs cropped to the region that matters, each well under 150 KB. **When a reference changes, review the
new picture in the pull request as an image**, and only commit references made from the demo projects in `demos/`.
They are generated on Linux under Mesa software rendering with the fonts the build ships and the harness's own
fontconfig and GTK settings (above), so one set of references holds on every Linux machine. Update them with
`KICAD_UI_UPDATE_REFERENCES=1`.

A comparison that differs is captured again, after the screen settles, for up to 20 s (`CHECK_SETTLE_TIME`) before it
fails, because a loaded machine can finish a canvas redraw seconds after the screen has looked still; a real difference
stays on every attempt. Under load the suite also relies on these, all in the harness: `wait_idle` needs the editor's
processor time to be still as well as the screen (a redraw that has not started leaves the screen unchanged); a click or
a drag first waits for the editor to catch up (`wait_editor_quiet`), because the editor reads the pointer when it handles
the event, not when it was sent; the old-format bar is waited for before it is closed, since a click on its button
before it is drawn lands on the canvas; and no wait gives up in under 60 s (`MINIMUM_WAIT`). A moving thing that
is not the point of a picture (the pointer's crosshair, a part frozen mid-move) is masked rather than waited for.
`KICAD_UI_TIME_SCALE=<factor>` multiplies every wait's time limit (a sanitizer build is two to three times
slower), and `-DKICAD_QA_TIMEOUT_SCALE=<factor>` the cases' own ctest time limits.

A still screen does not say that something has happened: on a loaded machine it is also still beforehand. So a case
opens a menu with `open_menu`, which waits for the menu's own window and fails, saying so, if none comes, and waits
for it to go with `wait_for_popup_gone` after the click that closes it; and it does not wait for the picture to change
after a step that may change nothing, such as a raise: `raise_window` returns once the X server's stacking order has
the window on top.

A wait on the editor that expires says in its message which step waited and what the editor was doing, and leaves the
screen in the output directory as `<case>.quiet_timeout.actual.png`. Such a wait, and a `wait_idle` whose screen never
settles, also record what each of the editor's threads was doing: its state and, where `gdb` is installed, its call
stack, in `<case>.quiet_timeout.stacks-<n>.txt` or `<case>.idle_timeout.stacks-<n>.txt`. A case keeps at most three.
Each process the harness starts permits the harness and its descendants to trace it, so the debugger needs no
privileges.
`ui_quiet_timeout_stacks` checks this with a process of its own in the editor's place.

Two traps when sending input, both handled by the harness. A menu entry below a submenu is reached with
`click_menu_path`, which points at the submenu's entry and waits for its window: on a loaded machine a click on that
entry can leave the submenu closed for good. A key is sent with `key()`, which leaves out `--clearmodifiers` while a
mouse button is held, because the option releases the button and ends a drag (`ui_key_during_drag` checks this).

## The cases

| Test | What it checks |
|---|---|
| `ui_startup_{pcb,sch}` | The editor starts, the title names the project, and the menu bar, the toolbars (top, left, right) and the panels (and the schematic hierarchy) match their references. |
| `ui_key_sequence_route` | In the PCB editor a fast `P` `T` starts Route Single Track (status bar and message panel match the reference), and two presses of Esc end the route and then the tool. |
| `ui_rules_editor` | `D` `R` opens the PCB Rules and Constraints Editor (the title carries the unit) on a demo with a rules file of four rules, one disabled. Captured: the root table and tree, a kind's table, a rule's selection with the place for its page. Then edits through the table, each captured: a check box disables a rule (gray and italic), Esc leaves a name as it was, Enter keeps a new one, a typed priority moves a rule, Duplicate and New Rule add rules, Delete asks first. Nothing is written until Apply; the saved `.kicad_dru` then holds the names, the order and the disabled marker, OK closes, and the editor opened again shows the same table. A rule's page (piece R4) comes first, on the rules as written: the pages of a clearance rule, a rule with a net class scope, a net class value, a hole clearance rule scoped to an area, a via style rule, a text rule and a fixed row are captured. One rule is edited on its page (its first scope becomes a net class, its clearance goes under the board's minimum, a comment is typed), Test Queries reports its count, and Apply writes it while every rule that was only looked at stays byte for byte; a net class value is edited on its page and reaches the class, not the rules file; after the board is saved the project holds the lowered minimum and the new class value. |
| `ui_rules_settings` | The rules editor's Defaults and Limits pages, each found through the tree's search box and captured: Board Minimums, Solder Mask/Paste, Pre-defined Sizes, Teardrops and Length-tuning Patterns. A minimum typed on the first page is kept with OK, and the project holds it once the board is saved. `O` `W` opens the editor on Pre-defined Sizes. `C` `O` (Project > Project Options) opens Board Setup, captured with its tree: no Design Rules branch. |
| `ui_rules_links` | The links from the rules editor's pages of limits and defaults to the rules that also set a value (#768). The "Also on the ... page" icons beside the mask expansion, the mask web width and the spoke count each show the node of their kind; on Board Minimums the minimum clearance's badge lists what also sets it, and its entries show the rule of the file in its page, the value of a net class in its row, and the kind's node. Each result is checked against the same node selected by hand in the tree (the right-hand side of the dialog is the same picture, and not the picture the click was made in), and the whole dialog is captured. |
| `ui_layer_stack_manager` | `D` `K` opens the Layer Stack Manager on the demo board (a two-layer board with silkscreen, paste and mask on both sides). Captured: the Stackup tab, whose row shades are read from the screen and must differ in luminance pairwise by 0.1 (the kinds can be told apart without color); a dielectric selected; the Impedance tab; the Via Types tab. A sublayer added and canceled leaves the title unmodified. Then a copper pair from Features, a sublayer from Add, and the Modify Layer dialog are captured, OK marks the board modified, and after a save the board file holds the new inner layers; the manager opened again shows the four-layer stack. |
| `ui_rules_priorities` | The rules editor's Priorities... button opens Edit Rule Priorities on the selected kind. Captured: opened, a rule selected, Decrease Priority moving it, Increase Priority putting it back. Close returns to the editor; nothing is written until Apply, and the saved `.kicad_dru` then has the changed order. |
| `ui_rule_wizard` | `D` `W` opens the Rule Wizard over the PCB editor, on a demo with a rules file of two clearance rules. Its five pages are captured: the introduction; Choose the Rule Type with a name and a comment typed; Choose the Rule Scope with "A Net on a Particular Layer" and the net GND; Choose the Rule Priority with the new rule at 1, moved down one place and back; and the summary. Finish opens the rules editor on the new rule (captured). Nothing is written until Apply, and the saved `.kicad_dru` then holds the new rule last, with its condition, its layer clause and its comment, and the rules that were there unchanged. |
| `ui_annotate_schematic` | In the schematic editor `T` `A` `R` asks and resets every designator, `T` `A` `A` opens the Annotate dialog with its four processing orders and the proposed change list (captured), Accept Changes opens the Engineering Change Order with the designator rows (captured), and `T` `A` `U` annotates quietly without a dialog. |
| `ui_pour_refill_after_edit_off`, `_modified`, `_dependent`, `_auto` | #873: the three Preferences options that refill pours after an edit, each set at launch, on a board of its own with two pours (GND, VCC) and two tracks. A track is moved into GND, then VCC is moved onto the other track, each followed by Repour All, and each pour's saved fill is compared before and after the Repour All: equal means the option refilled it, different means it was left out of date. Off refills neither; modified refills VCC (the pour the edit moved); dependent refills GND (the pour the edit damaged) and leaves VCC, the pour the edit moved (#882); auto refills both. |
| `ui_save_added_extension` | #1179: the board is saved as a name with no extension, beside a board of that name with `.kicad_pcb`. The editor asks before replacing it, and Escape leaves it as it was. |
| `ui_ipc2581_compress_overwrite` | #1179: the IPC-2581 file chooser is answered with `out.xml` and "Compress output" then ticked, with an `out.zip` already there. The export asks, and Escape leaves the archive as it was. |
| `ui_import_fewer_layers_escape`, `_no` | #1179: Board Setup imports the settings of a two-layer board into an eight-layer one. Escape, or No, at "Inner Layers to Be Deleted" leaves all eight layers in the saved board. |
| `ui_simulator_workbook_folder`, `_variable` | #1179: the simulator writes the workbook the project names: one in a subfolder, saved when the simulator closes, and one named `$WBKCASE.wbk`, saved with Ctrl+S. The other workbook beside each is left alone. |
| `ui_positional_reannotate` | In the PCB editor a fast `T` `N` opens Positional Re-Annotate (the title carries the units), the dialog is captured with its five processing orders, scope and options, and Esc closes it. |
| `ui_3d_viewer_keys` | View > 3D Viewer (`V` `W`) opens the separate 3D viewer, a Shift+right-button drag changes the 3D picture, `2` hides the viewer and shows the editor, and `V` `W` shows the same orbited picture again. |
| `ui_layer_tab_bar` | The tab bar is there under the profile, a click on the B.Cu tab makes it active (tab, toolbar layer box and heads-up display). |
| `ui_layer_tab_options_{electrical,mechanical,other,bold,all_off}` | The Layer Tabs options (#221): each scenario turns its option off (`all_off`, all four), captures both ends of the tab bar, turns it on again (the first picture returns) and checks the stored setting. |
| `ui_heads_up_display` | `Shift+H` toggles the heads-up display, captured on, off and on again. |
| `ui_heads_up_over_selection_{normal,mask,dim}` | A selection that spans many layers stays behind the heads-up display (#849), on a small test board in `projects/heads_up_selection/`: a mounting hole on ten copper layers is panned under the corner text and selected with Find Similar Objects in each of its display modes. The brightest pixels of the text, found while nothing is selected, must keep their luminance, and the corner is captured. |
| `ui_route_heads_up_line`, `_gauge`, `_gloss`, `_accordion` | The display's routing lines while a short track is routed from a pad (modes and sources; net length with the track being laid); `Shift+G` hides and shows the net length, and is the display following the cursor with no route running; `Ctrl+Shift+G` steps the gloss strong, off, weak, strong; `Shift+A` finishes the route and the length tuner takes over with the track just laid under the cursor, a pattern is placed on it and the saved board still holds the route (#218). |
| `ui_route_keys_two_subnet`, `_pair`, `_miter` | The routing keys of #218 piece 2, on a small board of their own: `Shift+T` makes the next nearest unconnected pad the target (the leading ratsnest line) and comes round again, `Shift+C` turns the swapping off and on, and with no route running it is clear highlight; `Shift+6` steps a differential pair's gap and `Shift+B` its width and gap together, read in the display's routing line, and neither does anything routing a single track; `1` and `2` step the length tuner's miter (the corner radius) of the pattern being sized. |
| `ui_route_center_break_selected`, `_unselected` | The center handle of a selected track (#1086), on route_keys_two's lone straight track: the dot on a track selected by a click and none for a right-click's hover selection; a pull off the center slides it (three segments), a pull from the center breaks it (five), square to the track or first along it; a press held still changes nothing. With the left button set to drag any item, a press on the unselected track slides it. |
| `ui_route_spread_tracks_undo_picking`, `_undo_spreading`, `_fill`, `_shift_click` | The three ways Spread Tracks (`U` `S`) ended the editor (#1138), on three parallel tracks: `Ctrl+Z` before the track is picked brings a deleted line back and the tracks still spread; `Ctrl+Z` and `B` (fill all zones) while they are spread are refused and the spread goes on; a Shift click beside a track, with snapping off, spreads nothing and changes nothing. |
| `ui_route_drag_heads_up` | The display's drag line while the router slides a track (#514): in Route Single Track with no route running, `M` `D` on the long track of route_keys_two's board starts the router's drag, and at two places the pointer pulls it to the display says more than it does at the same place with no drag, and differs between the two; Esc ends the drag and the display is as it was with no drag. The drag starts from the keyboard, so no button is held (#910). |
| `ui_route_escape_shove`, `_walkaround`, `_highlight`, `_loop_shove`, `_loop_walkaround`, `_loop_highlight`, `_via_placed`, `_via_on_cursor`, `_pair`, `_tool`, `_untouched` | Leaving a route (#1137): on route_keys_two's board a track, a via or a differential pair is placed with clicks, then Esc (or the measure tool), and the saved board is read from the file: what was placed is there, what was only on the cursor is not, the track the cursor pushed is back, a track that loop removal would have taken is kept, and one undo takes the route away. With nothing placed the board stays unmodified. |
| `ui_messages_panel` | After a design rule check against a 100 mil clearance rule, View > Panels > Messages shows one row per violation (Class, Document, Source, Message, Time, Date, No.), captured; a click selects a row and fills the detail pane with its objects and rule (captured); a double-click zooms the board in on the violation and selects its objects (the board and the Properties panel are captured, and the board must differ from before). |
| `ui_drc_overlay` | After a Design Rule Checker run against a 100 mil clearance rule, the violating objects are in the DRC color with the background-color pattern, the gap text shows once zoomed close, and no marker glyph is drawn (zoomed to fit, nearer and close up). |
| `ui_violation_hover` | After a run against a 100 mil clearance rule, the cursor over a violating track puts the violation above the net line of the heads-up display; the right-click Violations submenu lists it, its entry opens the detail box, and Open Rule shows the rule selected in the rules editor (heads-up display, submenu, detail box and editor captured). |
| `ui_exclude_violation` | #1008: on a project opened with one exclusion, the right-click Violations submenu of the track lists the excluded violation, and its detail box removes the exclusion and excludes it again (the box captured both ways). After the project is closed and opened again, the marker's own Violations submenu does the same with Remove Exclusion and Exclude Marker. Each change is read in the saved project file. |
| `ui_drc_run_exclusions` | #1006: on a project opened with one exclusion, the rules file is broken, and Run DRC is pressed in the checker that the Plot dialog's Run DRC... opens. The checker says that the rules could not be compiled (captured), and after both dialogs and then the editor are closed, the project file, written as the editor closes, still holds the exclusion. |
| `ui_online_drc` | with `editing.online_drc` on in the editor's settings, R10 moved onto a neighbor draws the DRC color on the board with no `T` `D`, one picture of the board is kept, and R10 moved back takes the color away. |
| `ui_online_drc_whole_board` | On-line DRC on its worker thread (#340), on the largest demo board: a board minimum changed in the rules editor and OK start a check of the whole board, during which the pointer is moved over the canvas ten times a second and no move may wait more than 100 ms before the editor handles it, less the time its threads spent waiting for a processor (moves sent through XTest, their handling read from the editor's trace `KICAD_INPUT_TIMES` on the same monotonic clock; publishing the result is reported apart). A second run is stopped by a click on the box's Cancel and the status bar says incomplete (captured). A third, under the violation limit, is let finish, and the on-line markers equal the on-line kinds' markers of a batch run (`C` `C`), as the trace `KICAD_ONLINE_DRC` lists them. The delays are printed with the load average. |
| `ui_online_drc_drop_undo` | #475: with on-line DRC on, R10 dropped onto a neighbor and `Ctrl+Z` pressed as soon as the drop's commit has reached the on-line check, so that its check is running (the keys go through `XTest`, with no process started between them), then three more times the redo of the drop and `Ctrl+Z` the same way; each undo must reach the on-line check within a second of its key, less the time spent waiting for a processor, so that it does not wait for the check, and the board must look as it did before the drop (how long the screen takes is reported). `Ctrl+Y` brings the drop back. |
| `ui_drc_dialog` | `T` `D` opens the Design Rule Checker (the title carries the unit). Captured: Report Options, then the Electrical page of Rules To Check (a row for each kind, with Online, Batch and Severity; Online is a dash for a kind that cannot run on-line yet and ticked for the others). A click on the Batch box of Un-Routed Net and on the Online box of Clearance, then OK, and after a save the project holds `unconnected_items` as `ignore` and `rule_online.Clearance` as false; the dialog opened again shows both. Run Design Rule Check... closes the dialog, runs the batch against a 100 mil clearance rule and shows the Messages panel with the rows of the violations (captured). `T` `M` clears the violations, so the panel empties (captured), and `C` `C` runs the check again without a dialog and shows the same rows. |
| `ui_browse_violations` | `Shift+V` with nothing running shows the Messages panel (captured). With Route Single Track running, the same key opens the via-size popup at the pointer, which `Esc` closes. |
| `ui_panel_keys` | `F12` hides and shows the selection filter, `F4` hides every pane and shows them again, the panel column captured each time. |
| `ui_docked_3d` | 3D Layout Mode in the Board tab: `3` shows the board in 3D in place of the 2D canvas with no other top-level window (the editor's windows are counted), an orbit drag turns it, `2` shows the 2D canvas as it was, `3` shows the orbited camera again, and a part deleted while the 2D canvas is shown is gone from the 3D view when `3` shows it next. The 3D pictures are compared only within the run. |
| `ui_docked_3d_state` | What each view keeps while the other is used: the window made smaller with `3` shown, then `2`, shows the 2D canvas as the same resize made in 2D does (zoom and center kept, not refit to the sheet); and the docked 3D view's solder mask keeps its color when View > 3D Viewer opens the separate viewer, which follows the plot settings. The color is the commonest strongly colored pixel of the 3D view. |
| `ui_document_tabs` | The PCB editor's strip of document tabs with the board alone: one tab with the file name over the canvas, `Ctrl+Tab` leaving the view as it was, the modified mark on the tab after a part is nudged and off after saving, and `Ctrl+F4` closing the board's tab and so the editor. |
| `ui_appearance_ctrl_tab` | #1037, for #917: with the Layer Stack Manager's tab open behind the board and the focus on a check box of the Appearance panel, Ctrl+Tab is the panel's: the board's tab stays the active one, and the second press shows the copper layers alone (the preset All Copper Layers). Ctrl+Tab from the Layer Stack Manager steps the tabs first, as the control. Compared by pixels between captures of the run. |
| `ui_sheet_tabs` | The schematic editor's sheet tabs on the two-sheet hierarchy demo: the root sheet's tab alone, then a tab for each sheet opened from the hierarchy navigator (captured), a click on a tab going to that sheet, `Ctrl+Tab` back to the sheet shown before, `Ctrl+F4` closing a tab and showing the one that takes its place with the schematic unmodified and the sheet opening again, and the modified mark on a tab after an edit and off after saving. |
| `ui_sheet_root_close` | Closing the root sheet's tab (its close button) closes the schematic (#644): with unsaved edits the "Save Changes?" prompt comes first, and cancelling it leaves the editor, the root sheet and the modified mark as they were; saved, `Ctrl+F4` on the root tab ends the editor's process with exit code 0. Judged by the process, the title and the prompt's window, with no picture. |
| `ui_panel_focus` | `Shift+F12` opens Search; a click in its box, a click on the canvas, `Shift+F5` and "R1" fill the box. A second `Shift+F5` and `Q` toggle the units (the status bar) and leave the box reading "R1". |
| `ui_tab_strip_keys` | #1054, for #917: with the focus on the board's own tab in the document strip, `L` shows the Appearance panel's Layers tab again. No menu holds `L`, so the frame's key handler must take it to the tools. Compared by pixels between captures of the run. |
| `ui_schematic_wire_menu` | A right-click on a wire in `pic_programmer` selects it (Properties panel) and opens a context menu with Wire Actions, found as a new window at the pointer and captured. |
| `ui_schematic_nudge` | Select a symbol, press `Ctrl+Right`: the Properties panel shows X moved by 50 mils, the title shows it modified, and after a save exactly one symbol in the file moved, by 1.27 mm in X. |
| `ui_symbol_saved_under_properties` | Open the Symbol Editor on a placed symbol (`Ctrl+E`) and Symbol Properties beside it, hide the pin numbers in the Symbol Editor and save (#1161): every page of the dialog is visited and OK pressed with the editor still running, and the saved schematic keeps the pin numbers hidden. |
| `ui_nudge_keys_sch`, `ui_nudge_keys_pcb` | With a part selected: plain arrows and `Shift`+arrows leave the file unmodified; `Ctrl+Right` and `Ctrl+Up` move it one grid step (1.27 mm in the schematic editor, 0.5 mm in the PCB editor), `Ctrl+Shift+Right` ten; in the schematic editor the wires follow; each nudge is one undo step (three undos restore the original). Read back from the saved file; no pictures. |
| `ui_in_place_editing` | Select U2B's value in `pic_programmer`, press `F2`, type a suffix and press Enter: the title shows it modified and the saved file has the new value, in no other field (the units of U2 share it). One undo restores it (a second save). `F2` and Esc leave the value unchanged. Checked through the saved file and the title, no pictures. |
| `ui_kictium_isolation` | `kicad-cli version` and the PCB editor (started, then quit with Ctrl+Shift+Q) run under strace in a scratch `HOME` and XDG directories with none of the `KICAD_*_HOME` overrides. Every path they touch under the scratch tree must be in the program's own directories (`kictium`), an ancestor of one, the project copy, or a toolkit file named for neither program; nothing in the real home or in `/tmp/kicad` may be touched; and the final listing is held to the same rule. Not a picture case. |
| `ui_2d_presets` | A new project under the profile starts in Kictium Transparent 2D (the settings file names it, the board region is captured); the Appearance panel's View selector switches to Kictium Standard 2D (captured again, pours opaque, the settings file names the new theme), and after the editor closes the project's `.kicad_prl` holds opacity 1.0 everywhere. |
| `ui_stack_draw_order` | The demo board (copper and silkscreen on both sides) from above with F.Cu active, with B.Cu made active (it comes to the top), flipped with Ctrl+F (View > Flip Board) with B.Cu active, and with F.Cu active again; the board region is captured each time. |
| `ui_layer_tab_menu` | A right-click on the F.Cu tab shows the layer tab menu in Altium Designer 21.7.2's order (Hide and Highlight naming the tab, each with its swatch, then Hide Layers, Show Layers, Layer Stack Manager, Configure Drill Symbols, Layer Drawing Order, Layer Tabs options, the three name lengths, Show Layer Numbers, Flipped); the menu and the Hide Layers, Show Layers and Layer Tabs options submenus are captured. Layer Stack Manager opens the Layer Stack Manager (captured). The case turns GTK's menu pictures on, which the suite leaves off, so the swatches show. |
| `ui_layer_tab_names` | Use Medium, Short and Long Layer Names and Show Layer Numbers change the tab labels (the tab bar is captured each time); Flipped puts the board in the flipped view and takes it out, and matches View > Flip Board in the same run. Both choices are in the PCB editor's settings (`aui.layer_tab_name_length`, `aui.layer_tab_numbers`) after the editor closes. |
| `ui_layer_highlight` | Highlight on the bottom and the top tab, measured by luminance: the mean luminance of the board's pure red (top layer) and pure blue (bottom layer) pixels, read before and after, must keep the highlighted layer's value and put it at least 3 times above the other layer's (4.2 and above 200 as built; the dimmed mode gave 1.5 for the blue layer, which is why Highlight uses the hidden mode). Choosing it again restores the board. |
| `ui_layer_drawing_order` | The tab menu's Layer Drawing Order... opens Preferences > PCB Editor > Display Options with the sixteen classes listed in Altium's order and Promote, Demote and Default beside them (captured). Promoting Top Solder Mask three places draws the mask over the copper (captured); the promoted order is also captured with B.Cu active, flipped, and in the highlight display. Default and OK draw the board as the shipped order did, and a promotion saved with OK is in `display.layer_drawing_order` of the PCB editor's settings after the editor closes. |
| `ui_find_similar_{pcb,sch}` | Select a footprint (or a symbol), press `Shift+F`: the status bar says "Choose Template Object", a click on the object opens Find Similar Objects (captured, with Object Kind preset to Same and the rest to Any), and OK closes it with every object of the kind selected: the Properties panel's header names the count ("and 62 more" for the demo board's footprints) and the board or sheet is captured with the matches drawn selected. |
| `ui_find_similar_modes` | Find Similar Objects in the PCB editor with a pad as the template and its Net set to Same (three pads match), the editor started with the remembered display mode Dim in its settings: the dialog opens showing Dim. Normal: matches selected, board as it was. Dim with Create Expression: the dialog shows the expression and "3 objects matched", and Cancel keeps the dim. Mask with the rows: the same selection (compared by picture), and Cancel keeps the mask. The mean luminance of the board is measured in each mode (Mask nearly black, Dim faded; the modes differ by luminance, not hue, for users who are color blind) and `Shift+C` brings the Normal luminance back. Zoom Matching zooms on each Apply, and in a new dialog after the view is fitted again. |
| `ui_selection_memory_{pcb,sch}` | Select a footprint (or a symbol), `Ctrl+1` stores it in memory 1, `Escape` clears the selection and `Alt+1` recalls it: the Properties panel and the canvas are captured before, cleared and after. `Ctrl+Q` opens the Selection Memory panel (captured: memory 1 holds "1 Object", the others "Memory n is empty"); with Mask on, Recall on memory 1 dims everything else, and after `Escape` closes the panel the canvas is captured. |
| `ui_change_order_forward` | Under the project manager (the update commands need both editors in one process), `D` `U` in the schematic editor opens the Engineering Change Order over the PCB editor, on a demo whose C1 has another value in the schematic. The dialog is captured open, after Validate Changes (Check column) and after Execute Changes (Done column); the PCB editor's title shows it modified and the project folder holds a `PCB ECO` log with the value change of C1. |
| `ui_change_order_back` | The same from the PCB editor, on a demo whose C1 was renamed C29 with another value: `D` `U` asks how many differences there are (captured), Yes opens the Engineering Change Order over the schematic editor, captured open, validated and executed; the schematic's title shows it modified and the `SCH ECO` log holds `Change Component Designator: OldDesignator=C1 NewDesignator=C29`. |
| `ui_move_component` | `M` `C` says "Moving Component" (heads-up display and status bar); a click on R10 picks it up at the point clicked, the board dims and the display reads "Moving 1 Object(s)" with offset, rotation and side; `X` leaves the footprint alone and the display says to use `L`; a click places it and one undo puts it back; Esc puts it back at once. |
| `ui_move_modes` | `N` while moving U4 cycles the net lines Pad To Pad, Breaks, Hidden and back (the display's "Net Line Connect Mode" row and the lines drawn match their references, and Pad To Pad, Breaks and Hidden draw differently), and `Shift+Tab` with R3 and R4 (joined by a track) selected takes the track along (the object count goes from two to three, and the track is drawn with them) and a second `Shift+Tab` leaves it. |
| `ui_move_reroute` | `Shift+R` while R16 moves toggles Component Re-route: the heads-up display says "Moving [Component Re-route : Off]" and then "On" (captured), with it on the router's footprint drag carries the part and its tracks follow (captured, and the board differs from the plain move), a second `Shift+R` gives the move back with the heads-up display saying Off; Esc puts everything back, and a drop with re-route on moves the part and one undo restores it. The setting lasts, so the next move starts on the router's drag. Then Ctrl+E's Axes box: the pointer aligns with pads (the line and ring are captured, the status bar names `[Pad C4-2] [Pad P3-5]`, and the line has a WCAG contrast of at least 4.5 against the canvas beside it), and Esc takes the names away (#295). |
| `ui_move_reroute_drag` | The left-drag path of Component Re-route (#295): R16 is selected, the button is pressed on it and held while the pointer drags, `Shift+R` is pressed with the button down (once, twice and three times in different drags, and once on a drag that starts on the router because the setting lasts) and the release drops it. Every drop must take the part's pads from where they started (a picture of them differing in most of its pixels from the part unmoved, selected or not, so a highlight cannot pass for a move) and one undo must put the board back; with the router carrying the move the tracks follow (captured, and the board differs from the plain drag). The pointer is one XTest connection kept open while the button is held (a pointer moved by a later `xdotool` process is not delivered until the button is released) and the key goes to the window with `--window` (a key typed without it is not delivered either). The gesture goes on when the editor has taken in what it was sent, not on a clock: a move waits for its line in the editor's trace (`KICAD_INPUT_TIMES`), and each move and each `Shift+R` waits until nothing is unread and no thread of the editor is running or waiting for a processor, which is when the move tool or the router's loop has started (a move sent while the tool starts is lost, and the router's shove depends on the path it was given; #697). So the press lasts as long as the editor takes to get past the drag threshold, and the case lifts the long-press time (`DisambiguationTime` in `kicad_advanced`, through the harness's `advanced_settings`) to its maximum: a press held still for 500 ms opened the clarification menu, which took the rest of the gesture and left the part where it was (#905). |
| `ui_move_reroute_turned` | Component Re-route after the part is turned in the same move (#424): R16 is selected, the button is pressed on it and held, `Space` rotates it (`L` flips it) and `Shift+R` hands the move to the router's footprint drag with the part as turned; the release drops it, the part keeps its orientation, the tracks follow (captured, and the board differs from the unturned router drop and from the plain turned drop) and one undo puts the board back. A second `Shift+R` gives the turned part back to the plain move, and that drop equals the turned plain drag. Same gesture rules as `ui_move_reroute_drag` (#424). |
| `ui_move_placement` | `R` while a part moves cycles Ignore, Avoid and Push (the display says which); in Avoid R2 carried into R3 stops at contact; in Push R3 and R4 are pushed ahead of it and one undo puts all back; a click on a pad takes the part by that pad's center; Ctrl suspends snapping (the display's snap line goes); Ctrl+E opens the snap toggles, which hold the part until Esc. |
| `ui_jump` | `J` `C` with "R10" moves the pointer to the part and nothing else (the zoom readout, the board and the Properties panel are as they were); an empty box opens Components Placed, filtered by "r1" (captured); `J` `P` takes `U3-1`; `J` `A` pans to the absolute origin at the same zoom. |
| `ui_altium_export` | In the PCB editor a fast `F` `E` `A` (File > Export > Altium Designer Project...) opens the export dialog, which is captured; Export writes the `.PrjPcb`, `.SchDoc`, `.PcbDoc`, `.SchLib` and `.PcbLib` and the log into the project's `-altium` folder, and the summary dialog (files, the losses and the log file) is captured and closed with Enter. |
| `ui_click_selection` | On the demo board a spot over the B.Cu ground pour also lies on a piece of top silkscreen text. With B.Cu active a click selects the pour, a second click at the same spot the part whose silkscreen text lies there (a part's primitives are locked to it, so a click on its text, pad or outline selects the part), a third wraps to the pour (no menu). A right click there takes the pour each time, and the next left click still takes the part. With F.Cu active the first click takes the part. Shift+click on the selected part takes it out of the selection ("No objects selected") and again puts it back; Shift+click on a part adds it ("2 objects selected"). The Properties panel is compared. |
| `ui_measure_distance` | `Ctrl+M` prompts "Select Measure Start Point" (heads-up display and status bar); after the first click the display adds the distance line while the end point moves, in mm first and in mil first after `Q`; the second click opens the "Measure Distance" box; the command asks for a start point again; the yellow line and cyan dimension tags stay after a right-click ends it, their palette colors are found on the screen and their luminance contrast measured (at least 1.5:1 between them, 3:1 against the canvas), and `Shift+C` clears them. |
| `ui_measure_primitives` | `R` `P` prompts for a first and a second primitive (a click on nothing leaves the prompt up), shows the Clearance box for two pads, leaves the yellow tag, asks again, Esc ends it, `Shift+C` clears the tag. |
| `ui_measure_selected` | With R10 and C5 selected `R` `S` shows the Clearance box and leaves the tag until `Shift+C`; with one part selected the info bar says to select two. |
| `ui_board_report` | `R` `B` opens the Board Report (every item off, Report unavailable), All On, All Off, Report shows the whole board's report, and "Selected objects only" with R10 selected reports on that part alone. |
| `ui_footprint_editor_menus` | `T` `F` in the PCB editor opens the footprint editor (#303). Captured: the menu bar (File, Edit, View, Project, Place, Tools, Reports, Window, Help: no Design, no Route) and the Tools, Place and Project menus with a footprint open; `T` `R` opens Footprint Properties on its General tab and `T` `B` on 3D Models (the dialog's tabs captured). |
| `ui_gerber_viewer_menus` | The Gerber viewer (`kictium-gbr`) opened on a small top copper layer (#900); the viewer is not one of the harness's two editors, so the case adds it to the harness's table itself. Captured: the menu bar, the View menu opened by a click, and View > Units after `V` `U` `M` (Mils checked). |
| `ui_simulator_menus` | The simulator opened from the schematic editor (`T` `S`) on the rectifier demo, which loads its workbook (#901), sized to 1280 x 800 at the origin so the pictures hold nothing of the editor under it. Captured: the menu bar, the View menu opened by a click, and the View menu again after `V` `G` (Show Grid unchecked): a key sequence in a frame with no canvas. Then `R` runs the simulation and the plot changes, captured after the run: the simulator has no Reports root, so `R` is its own Run Simulation (#938). |
| `ui_git_quit_stalled_fetch` | Quitting the project manager does not wait for a background `git fetch` which has stalled (#1233): the demo project's copy is made a repository whose remote is a server in the case which accepts and never answers, and once the fetch has reached it the window is closed. The program must end within 10 s with code 0, and `git fsck` of the repository must pass. |
| `ui_project_manager_menus` | The project manager on the demo project (#902); the manager is not one of the harness's two editors, so the case adds it to the harness's table itself. Captured: the menu bar and the View menu opened by a click. `V` `P` `L` must then show the Local History pane under the project tree (captured), and View > Panels is opened with Local History checked. |
| `ui_symbol_editor_menus` | `Ctrl+Shift+E` on U2A in the schematic editor opens its library symbol (74LS125) in the symbol editor (#303). Captured: the menu bar (File, Edit, View, Project, Place, Tools, Reports, Window, Help: no Design, no Simulate) and the Tools, Place and Project menus; `T` `U` opens the schematic editor's Update Symbols from Library matching the symbol's identifier (its top captured); `T` `W` adds a fifth unit and `T` `V` removes it (the toolbar's unit list captured after each). |
| `ui_menu_first_opening` | The symbol editor's Tools menu (as `ui_symbol_editor_menus` opens it) is opened from the menu bar three times (#755). Each time the popup window's width is read from its geometry and its picture captured; the three widths must be equal, and so must the three pictures. The first opening used to be sized before its hotkey text was brought up to date, a narrower popup with its shortcut column further left. No reference pictures: the openings are compared with each other. |
| `ui_sch_library_panel` | The symbol editor opened on U2A's library symbol (74LS125), as in `ui_symbol_editor_menus` (#303). Captured: the left column with the library tree and the SCH Library panel (the demo library's symbols, Design Item ID and Description, 74LS125 chosen), and the middle of the canvas, where the origin is two thin lines across it; `V` `P` `S` hides the panel (captured) and shows it again as it was. |
| `ui_symbol_models_panel` | The symbol editor opened on U2A's library symbol (74LS125), as in `ui_symbol_editor_menus` (#303). Captured: the bottom of the window with the Editor pane under the canvas (the model list, empty for the demo's 74LS125, Add Footprint with its arrow, Remove and Edit disabled, and the preview's "There is no preview available"); `V` `P` `E` hides the pane (captured) and shows it again as it was. |
| `ui_symbol_models_footprint` | The Editor pane with a footprint (#303): the case gives the demo's 74LS125 the project library's `footprints:TO-92` in its copy of the demo, then opens it as `ui_symbol_models_panel` does. Captured: the footprint's row and its 3D view (pads only, as the TO-92 3D model is not installed), the row chosen with Remove and Edit enabled, and the 2D view after the 2D toggle. |
| `ui_model_manager` | The symbol editor's Model Manager (#303), Altium's `T` `A`, opened on 74LS125 as `ui_symbol_models_panel` opens it. Captured: the dialog as it opens (Mask, the library's symbols, 74LS125's models with the preview under them, Close) and with the mask `bc*`. Esc closes it. |
| `ui_library_options` | The symbol editor's Library Options (#303), Altium's Tools > Document Options (`T` `D`), opened on 74LS125 as `ui_symbol_models_panel` opens it. Captured: the window with the Properties panel showing the options (Selection Filter, General). |
| `ui_symbol_modes` | Tools > Mode in the symbol editor (#303), Altium's modes as KiCad's body styles, on 74LS125 as `ui_symbol_editor_menus` opens it. Captured: the Mode submenu with Normal alone and again with Normal and Mode 1; the toolbar's body style list after `T` `E` `A` (Add), `T` `E` `P` (Previous), `T` `E` `N` (Next) and `T` `E` `M` (Remove). |
| `ui_symbol_wizard` | The symbol editor's Symbol Wizard (#303), Altium's `T` `B`, on 74LS125 as `ui_symbol_editor_menus` opens it. Captured: the wizard as it opens (four pins, Dual in-line, the preview) and Cancel's question after Esc; No closes both. |
| `ui_zoom_readout_after_resize` | The zoom readout after a resize: the schematic editor fitted (`V` `D`), its window made smaller, so the automatic fit runs again; the status bar must not change when Fit Document follows, as it would if its zoom had been left from before the resize. No reference pictures: it compares its own captures. |
| `ui_update_from_pcb_libraries` | Update From PCB Libraries, Altium's `T` `L` (#303): the case moves pad 2 of the demo's own TO-92 in its copy of the demo, so the board's TO-92s differ (the KiCad libraries the other footprints name are not installed, so they show as not found). Captured: the Options (Layers To Include, every layer ticked) and, after Enter, the comparison window with the first differing component's details; Esc closes it and changes nothing. |
| `ui_destination_library` | Copy Component and Move Component (#303), Altium's Destination Library dialog: the case adds a library, `bench`, to its copy of the demo, opens 74LS125 in the symbol editor, moves it to `bench` (`T` `M`) and copies it back (`T` `Y`), then saves all (`F` `L`). Captured: the dialog with OK disabled and with the library chosen, for each, its Document Path column masked (it shows the case's scratch directory); Move's confirmation; the left column after the move. Checked: `bench`'s file holds 74LS125 after the move, the demo's file still does (left to be saved), and after Save All both do. |
| `ui_footprint_editor_panel` | The PCB Library panel on the demo's four-footprint library (#303): the panel as the editor opens it, RV2X4 chosen (its own primitives), the Mask `TO*` applied and cleared, a primitive chosen (it selects the pad on the canvas; the Properties panel says Pad), and Delete on TO-92, which asks and then removes the file from the library and the row from the list. |
| `ui_check_box_keys` | #1035, for #917: in the footprint editor, with the PCB Library panel's Zoom check box focused by a click, Ctrl+D shows the Appearance panel's Objects tab and L its Layers tab again. No menu holds either key, so the tool dispatcher must take them from the check box. Compared by pixels between captures of the run. |
| `ui_pcb_library_mask_choice` | The PCB Library panel's Mask and the chosen footprint (#863): RV2X4 chosen and hidden by the Mask `TO*`, after which Delete and Edit open no window and the library keeps RV2X4; then, the Mask cleared and RV2X4 chosen again, Delete asks its question (the control), Escape answers it, and RV2X4 stays. No pictures: the panel's masked and cleared pictures are `ui_footprint_editor_panel`'s. |
| `ui_footprint_editor_focus_keys` | #917 route B6: in the footprint editor, with one pad of RV2X4 selected, the focus on the PCB Library's Footprints list lets Q reach Toggle Units (the status bar's unit changes), and Ctrl+A reach Select All (the Properties heading says "22 objects selected"), while the list keeps Left, which does not move the cursor (the coordinates stay), and Down, which chooses the next footprint; with the focus in the Mask box, "TO" is typed into it, Ctrl+A selects its text and not the footprint's objects, and Q replaces the text and toggles nothing. Compared by pixels between captures of the run. |
| `ui_footprint_editor_paste` | What is pasted into the footprint editor arrives, or the editor says it did not (#1218): a footprint's contents and a board's contents are put on the clipboard with `xclip` and pasted into the demo library's RV2X4, each followed by a save. The saved file gains the line, the point, the zone and the image; a track and a via, which a footprint cannot hold, are counted in the information bar, also when they are all there is. |
| `ui_symbol_editor_focus_keys` | #917 route B6 in the symbol editor (#1027): with 74LS125 open and the focus in the SCH Library's mask box, Ctrl+A selects the box's text and not the symbol's objects, and Q replaces the text and toggles nothing; with the focus on the symbol list, Q reaches Toggle Units (the status bar changes), and Ctrl+A reaches Select All (the Properties heading changes), while the list keeps Left, which does not move the cursor (the coordinates stay), and Down, which chooses the next symbol. Compared by pixels between captures of the run. |
| `ui_symbol_tab_keys` | #1052, for #1028 and #917: with three symbols open in tabs of their own, `Ctrl+Tab` goes back to the tab used last and `Ctrl+Shift+Tab` the other way round to the third tab (with two tabs, both keys do the same), and `Ctrl+W` closes the active tab and leaves two that still step. `Ctrl+W` then closes those two and leaves the editor open; with no tab left, T B typed on the symbol list opens the Symbol Wizard, and `Ctrl+W` closes the editor's window. The tab strip is compared by pixels between captures of the run. |
| `ui_footprint_tab_keys` | #917 route B6: with three footprints open in tabs of their own, `Ctrl+Tab` goes back to the tab used last and `Ctrl+Shift+Tab` the other way round to the third tab, and `Ctrl+W` closes the active tab and leaves two that still step. `Ctrl+W` then closes those two and leaves the editor open, and with no tab left it closes the editor's window. The tab strip is compared by pixels between captures of the run. |
| `ui_menu_close_focus` | #917 route B8: in the PCB editor a footprint is rotated (Shift+R), the View menu is opened from the menu bar and closed with Esc, and Ctrl+Z with no click in between undoes the rotation: the board matches the one an undo from the canvas gives, with the pointer in the same place. On Linux the toolkit returns the focus itself, so this pins the result, not the handler. |
| `ui_properties_tab` | #917 route E1: with a footprint selected and the Properties grid's editor open on Reference, Tab steps to Value and then Datasheet, Shift+Tab steps back to Reference, the grid keeps the focus and the board stays unmodified. The picture after one Tab is a reference. |
| `ui_properties_shift_tab_viewports` | #917 routes E1 and A2 (#1027): on a board with two saved viewports, Shift+Tab in the Properties grid steps back a row and opens no window, and the view does not move; Shift+Tab on the canvas then opens the viewport switcher, and letting Shift go applies a viewport. Compared by pixels between captures of the run. |
| `ui_properties_invalid_length` | #880, for #879: with nothing selected, "abc" typed into Grid origin X of the Properties panel brings up the info bar "Invalid length." (captured), and the row, the title and the saved board keep the length typed before it. The lengths before and after the typo are read from the saved board. |
| `ui_pour_invalid_area` | #880, for #883: in a paused pour (`P` `G`, `Tab`), "abc" typed into Island Area brings up the info bar "Invalid area." (captured) and the row keeps the area typed before it. The pour is then placed with a last area, which is read from the saved board. |
| `ui_appearance_focus_keys` | #917 route E3: with the Objects tab chosen by a click, L (`showAppearanceLayers`) shows the Layers tab (a reference) and a Right arrow after it changes nothing; Ctrl+D (`showAppearanceObjects`) shows the Objects tab again. After a click on a net's name in the Nets tab's list, Ctrl+D shows the Objects tab and one L the Layers tab. The panel gives the canvas the focus back after both kinds of click, so the keys are the canvas's and the panel's own hook is not reached. The board is not changed. |
| `ui_library_tree_arrows` | #917 route E5: in the footprint editor's library tree, with the "footprints" library selected, Left collapses it (a reference) and Right expands it again, and the status bar's cursor coordinates do not change; a Left on the canvas, with a footprint open, does move them. |
| `ui_ipc_footprint_wizard` | Tools > IPC Compliant Footprint Wizard (`T` `Z`) in the footprint editor (#303, piece 2). Captured: the welcome page; Select Component Type for each family with its picture, and each family's dimensions page with the picture that names the letters (chip, QFN, QFP, SOIC); then a SOIC edited to 14 pins with a longer body, the options with the Most density level (its fillet goals and the name that follows it), the preview, and the footprint open in the editor after Finish. The library's folder then holds the footprint with 14 pads, a 12-line courtyard, silkscreen and fabrication lines, and pad 1 at the Most level's 2.25 x 0.65 mm. |
| `ui_units_toggle` | `Q` changes the heads-up display, the status bar, the grid box and the tags of a measurement together, and a second `Q` puts them back. |
| `ui_back_overlay` | A locked bottom-side footprint's ring and reference text over a top-layer pour (a small test board in `projects/back_overlay/`), under Kictium Transparent 2D: the ring's pixel is the theme's arithmetic (0.85 of the bottom overlay over the pour), a pixel in the text's box is the bare pour, and the region is captured (#232). |
| `ui_net_color_override` | Net color override and the net highlight keys (a small test board in `projects/net_color_override/`, SIG colored in the project): F5 draws SIG's track in its color and F5 again takes it off, OTHER's track never changes; Ctrl+click on SIG highlights it and dims OTHER, the heads-up display names the net with its length and node count, and Shift+C clears it (#223). |
| `ui_cross_probe` | The schematic and PCB editors in one process (`launch_pair`). `T` `C` in the PCB editor asks "Choose Object To Navigate"; a click on U3 is picked without leaving the PCB editor (its prompt stays, it stays on top), and the schematic editor has selected the symbol, zoomed in and dimmed the rest (captured); `Shift+C` clears the dim and the zoom stays; a right-click ends the probe and the next click probes nothing. The same from the schematic editor ("Choose Navigation Point", U2A), where the dimmed red track is measured against the board's background as a WCAG contrast ratio, undimmed and dimmed, and must lose at least three times its contrast (#301). |
| `ui_cross_select` | Cross Select Mode off by default (a symbol selected in the schematic editor selects nothing in the PCB editor); `Shift+Ctrl+X` turns it on (the settings file), and the Tools menu is captured on and off with no check mark either way. On, a symbol selects its footprint at once with no zoom, no dim and no change of the editor on top, an empty selection is mirrored, a footprint selects its symbol, and one of the sheet that is not shown clears the selection and leaves the sheet (#301). |
| `ui_cross_select_{dimming,zooming,reposition,focus,nets,pins}` | One sub-option or object kind of Cross Select Mode each. Dimming dims the board except U2 (contrast measured as above) with no zoom; Zooming zooms to U2; Reposition is off until `Ctrl+Shift+Y`, then centers U3 with the zoom as it was; Focus document brings the PCB editor to the top; with only Nets, a symbol selects nothing and a click on the VPP_ON wire selects its pads and tracks; with only Pins, a click on a pin of U2A selects its pad (#301). |
| `ui_navigation_preferences` | Preferences > Navigation (found with `T` `P`): the defaults captured (Zooming at Close, Dimming at 80, Cross Selection off with its options gray, three objects on), the Mouse and Touchpad page with auto pan on and its speed in pixels a second; ticking Cross Selection enables its options, and OK saves them with the page's defaults and `auto_pan_speed` 1200 (#224, #301). |
| `ui_undo_granularity` | One `Ctrl+Z` undoes a whole re-annotation, component move, interactive route (three fixing clicks, two vias and the target pad), polygon pour placement, Repour All and component placement, and `Ctrl+Y` redoes it, read from the saved file's item counts and part positions; the Edit menu reads plain "Undo" and "Redo", and "Nothing to Redo" when there is nothing to redo. |
| `ui_board_insight_hover_first_motion` | With the pointer already over the canvas when the PCB editor starts and the hover on, no hover box opens over several delays; one pointer move and a rest for the delay opens it (#432). |
| `ui_ratsnest_full_repaint` | The ratsnest looks the same whichever parts of the canvas the last repaint redrew (#784): with the demo's pours shelved (`T` `G` `H`) the ratsnest crosses rows of pads, and a picture after a pointer move (a repaint of the overlay alone) must match one after a pan away and back (a repaint of everything). The pictures are compared only within the run. |

## Where things are on the screen

The screen positions and regions the cases use are in two tables in `kicad_ui_harness.py` (`UiSession.POSITIONS` and
`UiSession.REGIONS`), read through `session.position( editor, name )` and `session.region( name )` (the start-up toolbar and panel regions are the exception, in `case_startup.py`).
They assume the Altium-style layout of the 1600x1000 window; a negative coordinate counts back from the window's right
or bottom edge, so a panel docked on an edge follows the window. The child widgets are not X windows, so the rest
cannot be found from the server: a change of layout is a change to those tables, and the references that follow it.

The one thing that can be read from the server is the editor's canvas, which is a GL window of its own:
`session.canvas_rectangle()` returns it, and `session.canvas_shift( 'pcb' )` how far down it is from where the positions
were measured (the schematic editor has a strip of sheet tabs over its canvas the same way). The strip of document tabs sits over the canvas, so the positions that hang from the canvas's top edge (the
old-format bar) follow it through that shift rather than through a number.

## Writing a case

Copy a small one (`case_heads_up_display.py`). A case is a script that calls `harness.run_case( case, name )`, where
`case( session, arguments )` uses a `UiSession`:

```python
session.start_editor( 'pcb' )                 # launches, closes the format bar, zooms to fit
session.key( 'p', 't' )                          # xdotool key, 25 ms apart
session.click( x, y, button = 3 )                # screen coordinates (the window is at the origin)
session.drag( x0, y0, x1, y1, button = 3, modifier = 'shift' )
session.check_picture( 'name', ( x, y, width, height ) )
session.capture( 'name', region )                # a picture to compare with another from the same run
session.wait_title( r'^\*' )                     # state, where it can be read
```

Then register it in `CMakeLists.txt` with `kicad_add_ui_test( name script.py [arguments] )` and make its references
with `KICAD_UI_UPDATE_REFERENCES=1`. A case that is meant to guard a behavior should be shown to fail with the behavior
broken (a scratch copy of `common/interaction/default.hotkeys` with a binding changed), and never commit that.

A case imports only the harness and the package `ui_common`, never another case (#856): editing one case must not
break another. When a second case needs a step, a point or a constant of a first, move it into the `ui_common` module
for its editor or fixture (`rules_editor`, `symbol_editor`, `pour_placement` and so on) and import it from there in
both. `check_case_imports.py`, the test `ui_case_imports`, fails on any other import of a module of this directory.
Colors are compared by luminance: `ui_common.colors.luma` for the Rec. 709 luma of a pixel, and the harness's
`relative_luminance` and `contrast_ratio` for WCAG contrast.

## Cases to add when each of these lands

Not on `reckless/main` when the suite was written, so not covered:

- **#193, the Kictium name:** the title, the About box and the window title under the new name (the `ui_startup_*`
  title checks, which look for the project name now, gain the product name).

## Timing waits

The `time.sleep` calls in the cases as of #816 (2026-12-19), by case and line. A new one goes in the list it belongs
to, or is replaced by a condition.

**Poll intervals.** The pause between two looks at a condition, inside a loop with a deadline; not a wait in itself:
`case_footprint_editor_menus.py:88`, `case_history_save.py:254`, `case_key_sequence_delay.py:103`,
`case_move_reroute_drag.py:82`, `case_symbol_editor_menus.py:77`, `case_symbol_models_footprint.py:101` and `:124`,
`case_update_from_pcb_libraries.py:93`.

**Deliberate timing waits.** The case checks that something does not happen within a time, paces input as a hand
does, or waits out a clock in the program; no state of the screen says the time has passed:

- `case_board_insight_hover_first_motion.py:47` and `:56`: four hover delays with no box, before and after a
  same-position motion. An absence has to be waited for.
- `case_destination_library.py:170`: more than a second, so a file system that keeps whole seconds gives the saved
  library a new modification time.
- `case_history_save.py:256` and `:487`: the pointer's pace, one move every few milliseconds, for the history's
  debounce to see a steady drag.
- `case_history_save.py:429`: four seconds, to wait out the history's first save and two retries at its one-second
  cadence; what is checked is the trace of those attempts.
- `case_key_sequence_delay.py:128`: past the old 300 ms delay, with no popup. An absence.
- `case_live_net_highlight.py:145`: Shift held for two seconds with live highlighting off, and nothing dims. An
  absence.
- `case_online_drc.py:323`: the pointer's pace while the on-line check runs.
- `case_online_drc.py:638`: the editor watched for an autosave period and a margin after the move back, and must not
  exit. An absence, polled.
- `case_preset_switcher_key.py:57`: after the first Ctrl+\`, no highlight and no menu. An absence.

**Sleeps that stand in for a state wait.** Each is a candidate to replace with the condition named, case by case:

- `case_board_insight_hover_first_motion.py:65`: the box after the second real motion; wait for the corner to change.
- `case_move_placement.py:145`: the part catching up with the pointer before the wiggle; wait for the board region to
  be still.
- `case_move_reroute.py:156` and `case_move_reroute_turned.py:171`: Ctrl+E's panel opening; wait for its window.
- `case_move_reroute.py:158` and `case_move_reroute_turned.py:173`: the Axes box taking the click; wait for the box's
  pixels to change.
- `case_preset_switcher_key.py:65`: the second Ctrl+\` changing the view; wait for the board region to change.
- `case_preset_switcher_key.py:72`: the third going back to All Layers; wait until the region matches the earlier
  capture.
- `case_violation_hover.py:82`: the Violations submenu opening on hover; wait for the menu region to change.

The harness's own sleeps (`kicad_ui_harness.py`) are poll intervals (`wait_for`, the load sampler, the picture
retries), the back-off between attempts to start Xvfb, and input pacing: a key held for `hold_ms`, the pause between a
carry's or a drag's steps, and `capture`'s optional `settle`.

## What cannot be made exact

- The editors draw the build's version, with the commit hash, in the schematic's title block: no picture of a whole
  schematic sheet is taken, only of panels, toolbars and menus.
- The 3D viewer's picture depends on the GL driver; it is only compared within a run.
- `xdotool` key and click events are real X events delivered to the focused window; the suite sets focus explicitly
  because there is no window manager.
