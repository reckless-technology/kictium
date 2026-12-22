# Local history: saving a large board without a pause

Local history keeps a git history of the project in its `.history` folder. A few seconds after an edit
(`system.local_history_debounce` in `kicad_common.json`, 5 s by default) it stores the project's files as one commit,
and the project manager's **File > Restore Project from Local History...** restores any of them. `auto_backup.enabled`
switches it off.

Each save used to format the whole board on the interface thread, so on a large board the editor stopped about 5 s
after every edit. On an 89.6 MB `.kicad_pcb` (27,137 items) the pause was 1.9 to 2.9 s, in 7 of 7 runs on Windows
(issue #554). This page says what the history does now and what to expect. Issues #554, #593 and #598.

## What it does now

- **The board's text is kept up to date between saves, in slices.** The PCB editor keeps the board file's text, one
  piece per item. After an edit it formats again only the items the edit named, while the editor is idle, in slices of
  4 ms with the interface thread free between them. An edit that names no item (Board Setup's OK, for one) makes the
  whole board due again, still in slices. A footprint too large for one slice is formatted in parts over several
  (#593). No slice runs while a dialog is open or while a tool is changing items in place.
- **The save takes the text, not the board.** Once the text has caught up, the editor prepares the list of the kept
  pieces while it is idle, and the save hands that list over as it is, with the board's closing (the footprints'
  embedded files among it) laid out from the footprint list the prepared one was made with. If the text has not
  caught up yet, the editor answers "not ready" in well under a millisecond, and the history asks again about a second
  later.
- **A save that is not ready costs almost nothing.** The documents' savers run before the project file's, in the
  order they were registered, so a board that is not ready ends the save before the project file is serialized. Once
  the history's repository has been opened, a save checks only that it is still there (#554).
- **The project file's settings are gathered on the interface thread; its text is laid out on a pool thread.** The
  net class assignments, the one setting whose map only the net settings themselves can write, are kept as JSON
  between changes; every write to that map, a load among them, makes it stale.
  Each JSON setting is made once, for both the comparison with the store and the store itself, and values are compared
  where they lie in the store, not copied out first (#620).
- **A new project's history is created on a pool thread.** The first save of a project with no history checks only
  that its folder is a project's; the pool thread creates the repository before the first commit. A read of the
  history asked for before that commit lands waits for it.
- **The formatting runs off the interface thread.** A pool thread joins the pieces, lays the text out as a save
  would, writes its line endings as a save does (CRLF on Windows, #611) and commits it. The history stores the bytes a
  save writes, so a restored board is the file a save would have written.
- **The commit is a hand-over that counts only once stored.** The editor records what it handed over, and counts the
  board as saved to the history only when the commit has been stored. A hand-over whose commit was dropped or failed
  is offered again at the next save.

## Next: a save that keeps clear of a frame at a low clock

Not built. After #620 the worst steady save after an item edit still takes about a frame at 1.1 GHz ("What to expect").
What is left of the gathering after #620 is the settings' own getters, and copying and merging two JSON
documents (the project file as it was loaded, and the settings' store) into the one that is laid out as text. The merge
can go to the pool thread too:

- `JSON_SETTINGS::formatFileContentsLater()` would hand over two immutable shared copies, of the loaded document and of
  the store, and the list of paths to clear. The copies are kept between saves, and made again only when the live
  document differs from them. An explicit save would go on merging directly, and keep nothing.
- **It stays consistent.** Every setting is still read in one uninterrupted pass on the interface thread, at every save.
  The pool thread sees only documents that nothing writes once they are made: a changed setting makes a new copy, and
  an earlier task keeps its own. No signal says that something changed, so nothing depends on one being sent.
- **The comparison must be stricter than JSON's own `==`**, which takes 1 for 1.0 and 0.0 for -0.0, though they are
  laid out as different text. It must compare the types, and the sign of a zero.
- A merge that throws on the pool thread falls back to the file on disk, as a failed layout does now.
- **The cost** is two JSON documents kept in memory for each project, and a comparison and a copy at the first save
  after a change, which has not been timed.

A prototype took a further 0.09 to 0.11 ms off a gathering that began at 0.83 to 0.86 ms ("What to expect" has the
figures).

## What arms a round

A round runs only when a frame has armed it, and the project file's settings are serialized from the live project in
whatever round runs next, so a change to the settings is recorded only if some round is armed after it (#619).
`EDA_BASE_FRAME::OnModify()` arms one and also marks the document modified and, in the PCB editor, makes the kept board
text due again (a whole board, for an edit that names no item). A change that touches only the project's settings calls
`EDA_BASE_FRAME::RequestAutoSave()` instead, which arms the round and does nothing else: Assign Netclass, the layer
pair presets, the netclass colors, the IPC-2581 export's and Find by Properties' stored parameters, the tuning
pattern's defaults and the teardrop dialog. The project is saved when the editor closes, so these need no modified mark.
A change made outside a frame (library pins, the API's net classes, net class assignments and text variables) calls
`SETTINGS_MANAGER::RequestAutoSave()`, which arms every open editor, and does nothing when none is open.

## What to expect

An edit no longer stalls the editor when the history saves. The interface thread brings the board's text up to date
in slices of about 4 ms; the longest measured is under 8 ms, half of one frame at 60 Hz (16.7 ms). The board's text
catches up a few seconds after an edit, the save waits for it, and the commit follows on a pool thread.

The save itself, the autosave timer's one dispatch on the interface thread that takes the snapshot, takes 3.3 to 4.2 ms
on the board below with the processor near 4 GHz (before #620). At a low clock it has no margin, even after #620 made
the gathering of the project file's settings shorter: the worst steady save comes to 16.9 ms at 1.1 GHz after an item
edit, where a frame is 16.7 ms, and to 14.9 ms after Board Setup's OK. The first save of a project with no history
comes to 17.2 and 14.7 ms. One save was measured over a frame at about 1.0 GHz, at 17.57 ms.

**Windows 11, 6 cores and 12 threads, MSVC release build, the 89.6 MB board** (2026-12-11, #554). Seven runs, each one
Board Setup opened and closed with OK (the whole board due again).

The slices, sampled at 1 kHz with stacks:

| | Each run |
|---|---|
| Slices to bring the whole board's text up to date | 468 to 512, over 2.4 to 2.9 s |
| Longest slice | 5.7 to 7.9 ms; none over 8 ms |
| The save's hand-over of the board on the interface thread | 1.9 to 3.2 ms |
| The board's "not ready" answer | 0.01 to 0.04 ms |
| Where the board is formatted for the commit | Pool threads, not the interface thread (but for File > Save itself) |

The autosave timer's dispatch on the interface thread, before and after the changes of #554's ninth step:

| | Before | Now |
|---|---|---|
| A save whose board is not ready yet | 7.0 to 10.6 ms | 0.11 to 0.25 ms (42 saves) |
| A save that takes the snapshot | 9.7 to 25.8 ms; two of 7 over 16.7 ms | 5.7 to 12.2 ms; one of 14 was 21.2 ms |

Before: sampled at 1 kHz with stacks, in runs with the history's trace on, whose output adds about 3 ms to a save that
takes the snapshot. Now: wall times measured in the code in two runs without the trace; a third run, sampled, gave
7.4 to 11.0 ms for its seven snapshot saves.

The snapshot save does about the same work every time; the spread comes from the machine. A third timed run recorded
the processor's cycle counters at every context switch, so each stretch the interface thread ran has its clock and its
instructions per cycle:

- **A lower clock.** Six of its saves took 5.7 to 9.0 ms, at 4.1 to 2.9 GHz with 1.20 to 1.30 instructions per cycle.
  The clock accounts for most of that range: 5.7 ms at 4.1 GHz is 8.1 ms at 2.9 GHz, where 8.7 to 9.0 ms was measured.
- **Contention from other processes.** The seventh took 12.2 ms at full clock (4.0 GHz), with its instructions per
  cycle halved (0.66). While it ran, ten of the twelve logical processors were busy with other processes (among
  them the virus scanner and the operating system's update services), the save's own core's second thread among them.
- **One save over a frame, cause not measured.** The 21.2 ms save ran on one core without a break, with the other
  processors idle, but that run recorded no cycle counters.

The save's own work, in the code (two runs, wall time): the project file's settings gathered into JSON 2.3 to 2.8 ms,
the project file's text 0.7 to 0.8 ms, the board's snapshot about 2 to 3 ms.

**The same machine and board, after #554's tenth step** (2026-12-11): the save hands over a prepared piece list,
the project file's text is laid out on a pool thread, the net class assignments are kept as JSON, the board's closing
reuses the prepared footprint list, and a new project's history is created on a pool thread. Two runs of eight edits,
each from a project with no history, so the first edit is the project's first save. One run moved a footprint by
0.1 mm through the API; the other opened and closed Board Setup with OK. Wall times measured in the code, with the
cycle counters recorded at every context switch; each save ran on one processor without a break.

| | Item edits | Board Setup OK |
|---|---|---|
| Saves that ran near 4 GHz (3.9 to 4.2 GHz), measured | 3.70, 3.98 ms | 3.34, 4.16 ms |
| All seven steady saves, measured | 3.70 to 16.49 ms | 3.34 to 6.72 ms |
| The same, at the clock each ran at (GHz) | 1.15 to 4.18 | 2.85 to 4.14 |
| The first save of a project with no history | 8.58 ms at 2.65 GHz | 18.49 ms at 1.21 GHz |
| Of a steady save: the project file's settings gathered | 2.7 to 4.8 ms (12.7 ms at 1.15 GHz) | 2.4 to 4.9 ms |
| Of a steady save: the board's snapshot | 0.56 to 2.07 ms | 0.49 to 1.19 ms |
| A save whose board is not ready yet | | 0.12 to 0.22 ms (24 saves) |

The 16.49 ms save is the worst steady one: it ran at 1.15 GHz, under a frame with almost no margin. The first save
of a project with no history comes once per project; it took 28 ms before the repository was created on a pool thread,
24 ms of it creating the repository. Scaling the saves linearly to 4.0 GHz gives 3.1 to 4.8 ms, but overstates those
that ran at a low clock: the lower a save's clock, the higher its scaled time, because waits on memory do not shrink
with the clock. What remains is the gathering of the project file's settings, spread over many settings with no one
of them dominant; #620 took about two fifths off it (below).

**The gathering alone, on an Apple M1 Pro** (2026-12-22, #620): the project file of the Jetson demo (47 KB), gathered
over and over with no setting changed and no editor window, in a RelWithDebInfo build. Before and after ran in turn,
in eight pairs at normal priority and six under the background policy, which keeps a process to the slow cores. The
clock was not read. Each figure is the range over the runs; under the background policy the medians say more about the
wait for a core than about the work, so the shortest gathering of each run is given.

| | Before #620 | Each JSON setting made once, compared in place |
|---|---|---|
| Normal priority, median | 0.752 to 0.760 ms | 0.469 to 0.471 ms |
| Slow cores, shortest | 2.207 to 2.213 ms | 1.342 to 1.352 ms |

An earlier prototype that also merged on the pool thread (the next section), run on the same machine that day in six
rounds beside other work: 0.827 to 0.856 ms before, 0.507 to 0.530 ms with the two changes above, and 0.416 to 0.429 ms
with the merge moved as well.

**The whole save on a Windows 11 laptop, before and after #620** (2026-12-22, MSVC, RelWithDebInfo, the Jetson demo's
board, online DRC on). Three pairs of launches for each kind of edit, before and after in alternating order, with eight
saves in each launch. The clock was left free, and the interface thread's core cycles were counted over each save. The
table gives those cycles as time at 1.1 GHz, which takes a save's work to be the same number of cycles at any clock.
The steady saves at 1.0 to 1.5 GHz took about as many cycles as those at 2.5 GHz, or more, so the times are not
pessimistic. The first save is a launch's first, with no history yet; the worst steady one is the largest of the other
seven. Each figure is the median of the three launches, with their range:

| | Before #620 | After | Change |
|---|---|---|---|
| Item edit, worst steady save | 23.1 ms (19.4 to 25.8) | 16.9 ms (16.5 to 17.6) | -27% |
| Board Setup OK, worst steady save | 17.3 ms (16.9 to 18.3) | 14.9 ms (14.6 to 15.0) | -14% |
| Item edit, first save | 23.1 ms (19.2 to 24.1) | 17.2 ms (16.0 to 18.7) | -25% |
| Board Setup OK, first save | 19.5 ms (16.3 to 20.3) | 14.7 ms (14.7 to 15.1) | -25% |

Over every steady save, 21 for each build and kind, the median fell by 15% for item edits and by 2% for Board Setup.

As measured on the clock, with no conversion, one steady save after #620 was over a frame: 17.57 ms after Board Setup's
OK, at 1.0 GHz, 13.33 ms of it the gathering. The longest steady saves in wall time:

| | Before #620 | After |
|---|---|---|
| Item edit | 24.10 ms | 7.92 ms |
| Board Setup OK | 21.13 ms | 17.57 ms |

Every save over 13 ms ran at 0.9 to 1.33 GHz, a clock the processor chose itself. No item edit's save after #620 met so
low a clock, so its 7.92 ms says nothing about one. So #620 makes the worst saves shorter and more even, but at a low
clock a save can still miss a frame.

A restore of the autosave taken after the first edit wrote a file identical, byte for byte and with its CRLF line
endings, to the file File > Save wrote; before the ninth step's changes and after them.

**Linux, a 13th-generation Core i9 laptop, the same board** (2026-12-10, #593): the longest slice of the first edit fell
from 17.5 to 19.5 ms to 4.3 to 4.8 ms. Moving the 699-pad footprint formats it in parts, the longest 4.0 ms, where
whole it took 15.7 to 19.3 ms. The design target is no slice over 8 ms.

**Linux, a Core i9-13900HX under Xvfb, the same board** (#598): a track nudged, then the pointer moved every 5 ms for
12 s across the save. The longest the interface thread kept a pointer move waiting:

| | Run 1 | Run 2 | Run 3 |
|---|---|---|---|
| Before (formatting on the interface thread) | 711.8 ms | 719.6 ms | 716.3 ms |
| Now | 37.5 ms | 35.6 ms | 35.2 ms |

An idle editor's own worst wait on that machine is 46 to 67 ms, so what remains is the editor's ordinary work, not the
history. The save's hand-over took 1.95 to 2.00 ms. The first edit's whole board took about 180 to 300 slices, 0.7 to
1.2 s of the interface thread's time.

## Seeing it

Set `KICAD_ENABLE_WXTRACE=1` and `WXTRACE=KICAD_HISTORY_SLICES` (a release build on Windows sends the trace to the
debugger output). Each slice is one `history-slice` line, with its wall time and the interface thread's processor time
in microseconds, the items it formatted and how many are still due; each answer of the board's saver is one
`history-save` line (`not-ready`, `snapshot`, `saved-file`). The trace's own output takes time on the interface thread
(about 3 ms a line on Windows), so measure the save's cost with it off.
