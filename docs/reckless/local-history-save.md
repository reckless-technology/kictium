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
- **The save takes the text, not the board.** When the history saves, the editor hands over the kept pieces: a copy
  of their list, which takes a few milliseconds. If the text has not caught up yet, it answers "not ready" in well
  under a millisecond, and the history asks again about a second later.
- **A save that is not ready costs almost nothing.** The documents' savers run before the project file's, in the
  order they were registered, so a board that is not ready ends the save before the project file is serialized. Once
  the history's repository has been opened, a save checks only that it is still there (#554).
- **The formatting runs off the interface thread.** A pool thread joins the pieces, lays the text out as a save
  would, writes its line endings as a save does (CRLF on Windows, #611) and commits it. The history stores the bytes a
  save writes, so a restored board is the file a save would have written.
- **The commit is a hand-over that counts only once stored.** The editor records what it handed over, and counts the
  board as saved to the history only when the commit has been stored. A hand-over whose commit was dropped or failed
  is offered again at the next save.

## What to expect

An edit no longer stalls the editor when the history saves. The interface thread brings the board's text up to date
in slices of about 4 ms; the longest measured is under 8 ms, half of one frame at 60 Hz (16.7 ms). The board's text
catches up a few seconds after an edit, the save waits for it, and the commit follows on a pool thread.

The save itself, the autosave timer's one dispatch on the interface thread that takes the snapshot, usually takes 6 to
9 ms on the board below. It is not yet always under a frame: see the figures. The work to give it a margin continues
under #554.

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
