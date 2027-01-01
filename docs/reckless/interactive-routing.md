# Interactive routing: gap study and ordered plan

Issue #511. Status: study, nothing built. Reference commit: `reckless/main` at e6355f2999.

## 1. Goal

The owner, 2026-12-07: "it's the interactive routing tools that matter most to me. Making them easy to use,
frictionless, powerful and flexible. Interactive routing is one of Altium Designer's strengths and something I would
like Kictium to excel at."

Kictium is its own program with Altium-style interaction on KiCad's functions (`altium-style.md`). This study asks
where hand routing in Kictium has more friction than hand routing in Altium Designer, and orders the work that removes
it. The measure is friction while routing (keystrokes, stops, surprises, waiting), not the number of features.

It does not repeat what is already written down:

- the routing keys and what each was bound to: `altium-style.md#routing` and
  `altium-style-history.md#keys-by-command`, and #218 for the keys still open;
- undo granularity: #300;
- component placing and moving, including Component Re-route: #205;
- the interaction profile as a whole: #133.

## 2. What was studied, and how far to trust it

**Altium's side** is from Altium's public documentation only, read on 2026-12-07 and summarized in our own words:

| Short name | Page |
|---|---|
| [routing] | `altium.com/documentation/altium-designer/pcb/routing` |
| [interactive] | `altium.com/documentation/altium-designer/pcb/routing/interactive` |
| [activeroute] | `altium.com/documentation/altium-designer/pcb/routing/activeroute` |
| [pairs] | `altium.com/documentation/altium-designer/pcb/high-speed-design/interactively-routing-differential-pairs` |
| [tuning] | `altium.com/documentation/altium-designer/pcb/high-speed-design/length-tuning` |
| [drc] | `altium.com/documentation/altium-designer/pcb/drc` |
| [preferences] | `altium.com/documentation/altium-designer/pcb-editor-interactive-routing-preferences` |

Every Altium claim below carries one of two marks:

- **(D) documented**: the page says it in text that was read directly.
- **(C) needs an on-screen check**: the page was read only in part (the [interactive] page is very long, and its later
  sections on modifying routes, selection, fanout and retracing were reached only through a machine summary), or the
  documentation does not say, or two readings disagree. Nothing marked (C) should be built to until it has been seen
  in the program.

**Kictium's side** is from reading the code at the reference commit, cited as `file:function`. No build was made and
no test was run for this study, so a statement about what the code does on screen is a reading, not an observation;
where a behavior matters and is not obvious from the code it is marked "to confirm by test".

**Ratings.** Frequency is how often a person routing by hand meets the gap: *every route*, *every board*, or
*occasionally*. Size is the work on the existing router: *small* (the tool layer or the heads-up model only, a few
hundred lines with tests), *medium* (a new command or a contained change in one router algorithm), *large* (a new
placement algorithm or a change that runs through the shove and walkaround code).

## 3. What exists

The router is KiCad's push-and-shove router in `pcbnew/router/`. The pieces this study leans on:

| Piece | Code |
|---|---|
| The route loop: clicks, keys, vias, finish | `router_tool.cpp:ROUTER_TOOL::performRouting` |
| The drag loop | `router_tool.cpp:ROUTER_TOOL::performDragging`, `ROUTER_TOOL::InlineDrag` |
| Single-track placement, its modes | `pns_line_placer.cpp:LINE_PLACER::rhMarkObstacles`, `rhWalkOnly`, `rhShoveOnly` |
| Pair placement | `pns_diff_pair_placer.cpp:DIFF_PAIR_PLACER::rhMarkObstacles`, `rhWalkOnly`, `rhShoveOnly` |
| Dragging a segment, corner, arc or via | `pns_dragger.cpp:DRAGGER::Start`, `DRAGGER::Drag` |
| Dragging several segments | `pns_multi_dragger.cpp:MULTI_DRAGGER::Start` |
| Dragging footprints and blocks with their tracks | `pns_component_dragger.cpp`, `pns_block_dragger.cpp` |
| Optimizer (glossing) | `pns_optimizer.cpp:OPTIMIZER::Optimize` |
| Width, gap and clearance from the rules | `router_tool.cpp:ROUTER_TOOL::updateSizesAfterRouterEvent` |
| Via type, size and target layer | `router_tool.cpp:ROUTER_TOOL::handleLayerSwitch` |
| Attempt to finish | `pns_router.cpp:ROUTER::Finish` |
| Tuning patterns as editable objects | `generators/pcb_tuning_pattern.cpp`, `pns_meander_placer.cpp` and its kin |
| Heads-up routing lines | `router_tool.cpp:ROUTER_TOOL::updateHeadsUpRoute`, `pcb_heads_up_model.h:HEADS_UP_ROUTE` |
| The Altium-style keys | `common/interaction/default.hotkeys`, the router's context actions in `tools/pcb_actions.cpp` |

A good deal of Altium-style routing is already in place and is not a gap: the starting mode is Shove; `Space`,
`Shift+Space`, `Shift+R`, `Backspace`, `Tab`, `1`, `2`, `3`, `4`, `9`, `Shift+W`, `Shift+V`, `Shift+D`, `Shift+G`,
`Ctrl+Shift+G`, `Shift+A`, `Shift+T`, `Shift+C`, `Shift+B`, `Shift+6`, `Ctrl+L`, the numpad layer keys,
`Ctrl+Shift`+wheel and `Ctrl`+click all do something sensible (`altium-style.md#routing`); the heads-up display has two
routing lines; pick-up of the starting track's width is on; `Shift+F1` lists the keys of the running command.

## 4. The areas

Each area has four parts: Altium, Kictium now, the gap with its ratings, and the proposed issue or issues. Proposed
issues are numbered R1 to R23 for the plan in section 5; they are proposals, not filed issues.

### 4.1 Routing modes and conflict resolution

**Altium.** `Shift+R` cycles the conflict resolution mode while routing, while sliding a track and while dragging a
via (D, [interactive]). The modes named are Ignore Obstacles, Walkaround Obstacles, Push Obstacles, Hug and Push
Obstacles and Stop at First Obstacle (D); two autoroute modes (current layer, multi-layer) are in the list as well
(C). A mode switched off in the preferences leaves the cycle (D, [preferences]). The current mode is shown on the
status bar and in the heads-up display (D).

**Kictium now.** Three modes: Highlight collisions, Shove and Walk around
(`pns_routing_settings.h:ROUTING_SETTINGS::Mode`),
with "allow DRC violations" as a separate stored flag that matters only in Highlight collisions
(`ROUTING_SETTINGS::AllowDRCViolations`). `Shift+R` runs `router_tool.cpp:ROUTER_TOOL::CycleRouterMode`, which steps
Highlight, Shove, Walk around, stores the mode and updates the message panel. It does not place the head of the
route again, so the picture changes at the next mouse move (to confirm by test). The drag algorithm reads the mode
once, in `pns_dragger.cpp:DRAGGER::Start` (`m_currentMode = Settings().Mode()`), so `Shift+R` during a drag changes
the stored setting and not the drag in hand.

**Gap.**

- The cycle cannot reach "ignore": it needs a trip to the router settings dialog to set "allow DRC violations". A
  hand router wants this the moment the router refuses a track that he knows is right (a net tie, a tight escape).
  *Every board; small.*
- `Shift+R` does nothing visible in a drag. *Every route for a person who slides tracks to make room; small to
  medium*: the dragger has to be started again from the pick point with the new mode, keeping the cursor.
- Hug and Push as a mode of its own: Shove with the optimizer on already hugs after a push. *Occasionally; no issue
  proposed* until the owner misses it on a real board.
- Stop at First Obstacle: Highlight collisions without the flag draws through the obstacle and refuses the click.
  Close enough in effect. *No issue proposed.*

**R1. `Shift+R` cycles four states and takes effect at once.** The cycle becomes Ignore (Highlight collisions with
violations allowed), Walk around, Shove, Stop (Highlight collisions, violations refused); each press places the head
of the route again so the picture follows without a mouse move, and the heads-up line names the state. *Done when:* a
unit test steps the cycle through the four states and back, the stored settings match each state, and a route in
hand is placed again on each press (a test on the router with a fixed cursor).

**R2. The mode cycle works while sliding.** `Shift+R` during a drag of a track or via restarts the drag from its
origin in the new mode with the cursor where it is. *Done when:* a drag started in Shove and switched to Walk around
gives the same result as a drag started in Walk around to the same point (a router-level test), and the heads-up
display says the mode while dragging (R3). Built so (#517): the router keeps where a drag of a track or via started,
what it holds and how, and a press stops the drag, with nothing of it committed, starts it again there in the new mode
and takes it to the cursor; the test goes round the whole cycle from each mode and checks each press against a drag
started in that mode. A drag of a footprint or block is not started again.

### 4.2 The heads-up display and the in-route keys

**Altium.** The heads-up display and the status bar show the conflict mode, corner style, gloss effort, width mode,
via size mode and via type while routing (D, [interactive]); `Shift+F1` lists the keys of the running command (C,
seen earlier in the program per `altium-style-history.md#studied`, not found in the pages read).

**Kictium now.** `ROUTER_TOOL::updateHeadsUpRoute` fills `HEADS_UP_ROUTE` (mode, corner mode, look-ahead, width and
its source, via size and its source, the two layers, net name, net length, segment length, the pair's gap) only while
the router's state is `ROUTE_TRACK`; in any other state it clears the lines. So a drag shows no routing line at all.

**Gap.** Sliding is half of hand routing, and during a slide the display is silent: no mode, no net, no length, no
word that the shove failed other than the status item at the cursor (`performDragging`, "Track violates DRC").
*Every route; small.*

**R3. A heads-up line while sliding.** While a track, corner or via is dragged the display shows the mode, the drag
kind (45 degree or free angle), the net and its routed length as the drag changes it, and whether the result is
legal. *Done when:* the heads-up model has a drag line with a unit test for its text, and `performDragging` fills it
on every move and clears it at the end.

Keys with no action yet stay with #218. Two more are named by the pages read and are not in #218's list: `7` (drop
this connection and pick the next from the same pad; `Shift+T` covers the need) and `6` / `8` (via type, R10).

### 4.3 Finishing and auto-completing a route

**Altium.** `Ctrl`+click completes the connection from the cursor to its target automatically, when the target is on
the same layer and a legal path exists; otherwise nothing is placed (D, [interactive]). An option ends the command
at the target pad by itself (D, [routing]). Rerouting over an existing route and closing the loop removes the old
path (D, [routing]); `Shift+D` toggles loop removal in the route (D). Sub-options for loops with vias, antennas and
keeping the wider route are (C).

**Kictium now.** `Ctrl`+click runs `pns_router.cpp:ROUTER::Finish`: it finds the nearest ratsnest anchor
(`GetNearestRatnestAnchor`), calls `Move` to that point up to five times, and fixes the route only if the head
arrived exactly there and the target is on the current layer. It is the router's ordinary placement aimed at the
target: in Shove it pushes toward it, in Walk around it goes round one obstacle at a time. It is not a path search,
so a target behind two obstacles, or one that needs an approach from the far side, fails, and the cursor is warped to
where it got to (`performRouting`). Loop removal is `ROUTING_SETTINGS::RemoveLoops`, toggled by `Shift+D`. A route
ends by itself when a click lands on an item of its own net (`LINE_PLACER::FixRoute`).

**Gap.**

- Auto-complete succeeds only on easy targets. A hand router presses `Ctrl`+click on almost every connection once
  the hard part is done by hand; each failure is a stop. *Every route; medium*: a bounded search for the finish (try
  Walk around on both sides of each obstacle in turn, both postures, and take the shortest legal result, with a time
  limit) inside `ROUTER::Finish`, with no change to the placers.
- Loop removal runs only when a route's head reaches an item of its own net (`LINE_PLACER::Move` calls
  `PLACEMENT_ALGO::removeLoops` then) and it deletes only an old path that is one same-layer chain of segments and arcs
  between the same two joints as the new line. Two gaps came out of the tests of R5 below: a loop through a via pair
  and a loop across a width change in the old path are left in place. *Every board; small each*.

**R4. `Ctrl`+click finds a way round.** The attempt to finish tries, within a time limit, walkaround on either side
and both postures, whatever the current mode, and commits the shortest legal path; when none exists it says why in
the heads-up display and leaves the route as it was. *Done when:* router-level tests on fixture boards (a target
behind one obstacle, behind two, on the far side of a pad row, on another layer) pass, the last with a clear
refusal, and the time for an attempt is measured and stated in the pull request. Built so (#518): `ROUTER::Finish`
lays the route to the target from its last fixed point in the mode in force, in both postures, and fixes the shorter
that reaches it; only if neither does, or the mode only marks obstacles, does it try Walk around, which tries both
sides, in both postures. This departs on purpose from "the shortest, whatever the mode" above: the person chose the
mode, and a Shove that reaches the target is not replaced by a longer or shorter walk round it; Shove also keeps near
its old time. The whole search starts no new way after 300 ms; a way started in time runs to its end. With no way,
the route is laid back as it was and the reason is said on the routing line, or in the info bar when the heads-up
display is off. What the tests found: in Shove and Walk around the old
attempt already reached these fixture targets, since Shove walks round pads by itself; the gap was in Highlight
collisions, where the old attempt went straight through the obstacle (Ignore) or failed (Stop). On the large demo
board with a net's tracks taken out, Stop's old attempt failed on two of five nets that the new one finishes; an
attempt there takes 4 to 420 ms (the old one, where it worked, 2 to 200 ms), and a refusal on a fixture 85 ms.

**R5. Loop removal: say what it covers, then cover the rest.** Tests for a reroute that closes a loop on one layer,
through a via pair, and across a width change; whatever fails becomes its own fix. *Done when:* the three tests exist
and pass or each failure has an issue.

*Tests (`qa/tests/pcb/test_pns_loop_removal.cpp`, suite `PnsLoopRemoval`; each starts a route on a pad, fixes, moves
onto the end item and commits, with loop removal on unless stated; state of 2026-12-08):*

| Case | Result now | Test case in `PnsLoopRemoval` |
|---|---|---|
| New route closes a loop with an old track, one layer | removed | `LoopOnOneLayerRemovesTheOldPath` |
| Old path includes an arc | removed | `LoopThroughAnArcRemovesTheOldPath` |
| New route has a width change | removed | `LoopAcrossAWidthChangeInTheNewRouteRemovesTheOldPath` |
| New route ends mid-way on the old path | stretch removed | `EndingOnTheMiddleOfAnOldTrackRemovesTheStretchBetween` |
| Old path runs through another pad | kept (pad stays on) | `LoopPassingAnotherPadKeepsTheOldPathThatConnectsIt` |
| Old path has a locked track | kept | `LockedOldTrackKeepsTheOldPath` |
| Loop removal off (`Shift+D`) | kept | `LoopRemovalOffKeepsTheOldPath` |
| Old path goes through a via pair | **gap, #541** | `LoopThroughAViaPairRemovesTheOldPath` (expected failure) |
| Old path changes width | **gap, #542** | `LoopAcrossAWidthChangeInTheOldPathRemovesTheOldPath` (expected failure) |

The two gaps are marked as expected failures, so the suite stays green and the marker has to be removed by whoever
fixes them. Causes: a line is a same-layer chain, and `JOINT::NextSegment` ends it at a via, so a path through vias is
several lines and none runs between the two joints; and `NODE::FixupVirtualVias` puts a virtual via at each width
change, which `NextSegment` takes for a real one. `NODE::FindLinesBetweenJoints` is shared with the tracks spreader,
so a fix has to be made with that user in view.

### 4.4 Width and via size from the rules

**Altium.** The width starts from a chosen source (rule minimum, preferred or maximum, or the user's choice) (D,
[interactive]); `3` cycles the source and `Shift+W` picks a user width from a favorites list (D); `4` and `Shift+V`
do the same for the via, within the via rule's range (D). Picking up the width of the track the route starts on is
(C). Rules scoped to a room apply at its boundary (D). An option shrinks the track automatically to pass a gap that
the preferred width cannot (C, an advanced setting).

**Kictium now.** `updateSizesAfterRouterEvent` evaluates the clearance, track width and pair gap constraints for a
dummy track at a point and on a layer, and takes the constraint's optimum unless the user's width is explicit and in
range. It is called at the start of a route and after each click and layer change (`performRouting`), not on mouse
moves. `3` and `4` step through the board's width and via lists (the owner's decision, 2026-11-28). The heads-up
line names the source of the width.

**Gap.**

- A width rule scoped to a rule area takes effect at the click after the boundary, not at the boundary, so the track
  enters the area at the old width. *Every board that has such rules, otherwise never; medium*: the placer lays one
  width per head, so a change at a boundary means splitting the head there.
- No automatic neck-down between pads. *Occasionally; large*, and Altium keeps it behind an advanced switch. No issue
  proposed.

**R6. Width follows the rules as the route crosses a rule area.** The head is fixed at the boundary and continues at
the new area's width, as a click there would have done. *Done when:* a fixture board with a narrow-width rule area
routes in and out with the width changing at the boundary, in a router-level test, and the heads-up line's width and
source follow.

### 4.5 Layer changes and vias while routing

**Altium.** Numpad `+` and `-`, `*`, `Ctrl+Shift`+wheel and `Ctrl+L` change layer and add a via sized by the via rule
(D, [interactive]); `2` adds a via and stays (C; seen earlier, `altium-style.md#routing`); `6` cycles the via types
possible for the layer change and `8` lists them (D); clicking a connection line switches to its layer (D).

**Kictium now.** All the layer keys and the wheel are built (`handleLayerSwitch`, `onViaCommand`,
`PCB_ACTIONS::LayerActionForWheel`); `2` stays on the layer (`ACT_PlaceThroughViaStayOnLayer`). Via size comes from
the via diameter and hole constraints when the net class is in use (`handleLayerSwitch`). Blind, buried and micro
vias have their own actions (`ACT_PlaceBlindVia`, `ACT_PlaceMicroVia`) and there is a via stack command
(`onViaStackCommand`), none on Altium's `6` or `8`.

**Gap.** Only the via type keys. *Occasionally (boards with blind or micro vias); small.*

**R10. `6` cycles the via type and `8` lists the types.** `6` steps through, blind or buried, micro where the
stackup allows each for the pending layer change; `8` shows them as a menu at the cursor; the heads-up line names the
type. *Done when:* the keys are bound in the profile with a key test, and a unit test covers which types are offered
for a layer pair.

*Built (#528).* With a via on the cursor, `6` (`pcb.InteractiveRouter.CycleViaType`) steps it through the types its
layer change allows and `8` (`ShowViaTypeMenu`) lists them in a menu at the cursor, the current one ticked
(`PossibleViaTypes`, `pcb/router/via_type_choice.h`). A through via always; a blind via when one of the two layers is
outside and the other inside, a buried via when both are inside, nothing more between the two outside layers; a micro
via when the stackup puts exactly one dielectric between the two layers and it is not core, as DRC's micro via checks
have it. A microvia stack preset's via (Place Microvia Stack) is left as it is, since the stack it expands into expects
that micro via: `6` changes nothing and `8` lists only its type. A via that keeps the route on its layer (`2`) is
through only, and so is one whose two layers do not include the route's own, as when the router falls back on the layer
pair with no other end to aim for (`ViaTypeChoices`). The via takes the sizes the rules give its new type, judged on its
first layer as when it was put on the cursor (`ViaSizesForType`), so a full round of `6` gives it back the sizes it
began with; the heads-up line names it (Thru, Blind, Buried, Micro; a buried via was named Thru before). In a route with
no via on the cursor both keys do nothing, as Altium's page has it; with no route running they do what they did before:
with no command, `6` starts the differential pair router and `8` the pair tuner; with the router on and no route, `6`
starts a route at the cursor in the router's mode, as its loop always took that key, and `8` starts the pair tuner
(checked on screen, 2026-12-26). Altium's page also offers a stack of vias where suitable types stack to make the
change; KiCad's router places one via, so no stack is offered. Whether Altium keeps the chosen type for the next layer
change the page does not say: here the next via starts from the type its own command gives, as before.

### 4.6 Posture, corners, arcs and angles

**Altium.** `Space` flips the corner direction and `Shift+Space` cycles five corner styles, among them 45 degree, 45
and 90 degree with an arc, and any angle (D, [interactive]); the exact five names differ between two readings of the
page (C). `,` and `.` shrink and grow the arc radius (D). Any angle follows the cursor by the shortest path and is
meant to be used with strong glossing (D). `Shift+F` follows the contour of an existing object (D).

**Kictium now.** Four corner modes, 45, 90, arc 45 and arc 90 (`ACT_SwitchCornerMode45` and kin,
`handlePnSCornerModeChange`), with `Space` on `ACT_SwitchPosture`. The arc's size comes from the geometry of the
corner; there is no radius setting. Free angle is one flag and is honored only in Highlight collisions
(`pns_line_placer.cpp:LINE_PLACER::buildInitialLine`: `GetFreeAngleMode() && Mode() == RM_MarkObstacles`). The pair
placer does not read the corner mode at all: pairs are 45 degree only. There is no follow command; Walk around hugs
an obstacle only for as long as the cursor keeps it there.

**Gap.**

- Arc radius keys. *Every route for someone who routes with arcs, never otherwise; medium* (a radius limit in the
  corner builder and in the optimizer's treatment of arcs).
- Any angle with Shove or Walk around. *Occasionally; large*: the hulls the walkaround and shove use are octagonal.
- Follow a contour (a board edge, a curved slot, a neighbor track). *Occasionally; medium to large.*
- Arcs in pairs. *Occasionally; large* (with R21).

**R15. `,` and `.` set the arc radius of arc corners.** *Done when:* the radius is a session value shown in the
heads-up line, the corner builder honors it where the geometry allows, and a unit test covers the built corner.

*Built (#530).* That `,` and `.` shrink and grow the radius is Altium's (above). **The steps and the rules below are
our choice, not seen in Altium.**

- With no radius set, as every session starts, the arc is the largest that fits its corner, as before.
- `,` and `.` step the radius by 1 mil, or 0.025 mm with metric units, onto a multiple of the step. With Shift, where
  the two keys type `<` and `>`, the step is ten times that. The floor is 0, a sharp corner.
- A step that reaches the largest radius which fits the corner in hand goes back to no radius, and with no radius set
  growing changes nothing. So the number never runs past what can be laid.
- The radius is kept for the session. Where it does not fit a corner, that arc takes the largest that fits and the
  value stays; the routing line says both.
- The routing line and the message panel show the radius while it is set. In a mitered mode, at any angle and for a
  differential pair the keys change nothing and the routing line says why.
- A radius key lays the part of the route that is not fixed again, in the posture it is shown in. What a click has
  fixed keeps its arcs. While a radius is set, `Space` lays that part again too, in the other posture. Pairs do not
  read the radius.

The keys are bound as the characters `,` `.` `<` `>`. On a keyboard layout where `<` and `>` are not Shift with `,`
and `.`, set the two keys of the ten-fold steps in Preferences, Hotkeys (Decrease and Increase Corner Radius by Ten
Steps).

**R19. Follow mode.** `Shift+F`, then a click on an object: the route follows its outline at clearance until the
next click. *Done when:* a router-level test follows a board-edge arc and a track.

**R22. Any-angle routing that walks around and shoves.** Recorded for completeness; not to be started without the
owner's word (question 2).

### 4.7 Dragging, sliding and retracing existing tracks

**Altium.** Click, hold and drag slides a segment with its neighbors keeping their angles (D, [routing]); the
conflict mode applies and `Shift+R` cycles it (D, [interactive]); glossing applies during the slide and
`Ctrl+Shift+G` steps it (D). A via can be dragged with its tracks (D). Dragging the middle of a segment to break it,
`Space` cycling what a dragged vertex does, pushing vias on or off, and keeping a pair coupled during a slide are all
(C). Starting the route command on an existing track and routing a new path replaces the old one (D).

**Kictium now.** A mouse drag on a track runs `ROUTER_TOOL::InlineDrag` in the 45 degree mode
(`PCB_ACTIONS::routerInlineDrag`, `Drag45Degree`, `DragFreeAngle`); `DRAGGER` handles a segment, a corner, an arc
and a via in each of the three modes (`dragMarkObstacles`, `dragWalkaround`, `dragShove`, `dragViaWalkaround`).
Several selected segments drag together (`MULTI_DRAGGER`), a pair can stay coupled
(`ROUTING_SETTINGS::GetKeepDPCouplingWhenDragging`), and the dragged track is smoothed
(`GetSmoothDraggedSegments`, `GetOptimizeEntireDraggedTrack`). A click commits; `Ctrl`+click commits a drag that
violates the rules (`performDragging`). Breaking a track is its own command (`ROUTER_TOOL::InlineBreakTrack`). The
drag loop handles motion, click, cancel and undo and passes everything else on: no key changes the drag in hand.

**Gap.**

- No keys in the drag (mode, gloss effort) and no display: R2 and R3.
- Adding a corner means leaving the drag, running Break Track, and dragging again. *Every board; medium.*
- Otherwise the slide is as capable as Altium's, and for several segments at once more so.

**R9. Breaking a segment, sliding it, and the vertex actions, as Altium's are.** *Rewritten 2026-12-25: Kictium
copies Altium here (Jonny, 2026-12-25), which replaces the earlier proposal of a split on `Space`.* What Altium does,
checked in Altium Designer 21.7.2 on Windows on 2026-12-25, on a long horizontal segment between two 45-degree
corners, zoomed well in, each gesture twice, and what Altium's published page,
[Interactive Routing (modifying existing routes), version 21][altium-modify], says:

- **A press and drag on the center handle of a selected segment breaks it.** The segment's two ends stay where they
  were; between them a middle piece follows the cursor, joined to them by two new 45-degree segments, so the straight
  run becomes a step out of line, and the middle piece shortens the further it goes. It does not hug or push: dragged
  over a pad it showed a clearance violation. One undo restores the straight segment. The page calls this breaking a
  track segment: select it, then drag on its center vertex, which adds new segments.
- **A press and drag anywhere else on the selected segment slides it**, as the page describes sliding: the segment
  moves parallel to itself, its neighbors keep their directions and change length, and where it meets a pad it hugs
  round it (the run is broken there) and pushes a neighboring track aside. One undo restores it.
- **`Space` during a drag is Change Vertex Action**, as the drag's key list (`Shift+F1`) names it, beside Change
  Hugging Style on `Shift+Space`. The page names the actions Deform, Scale and Smooth and applies them when a vertex
  is dragged, not a segment; during segment slides five presses changed nothing, as that implies. Dragging the corner
  where a 45-degree segment from a pad meets the long segment, with each action set in turn as the default in
  Preferences (PCB Editor, Interactive Routing, Vertex Action; a key cannot be sent here while a mouse button is
  held), hugging style Mixed:
  - outward, away from the inside of the corner, the three did the same: the corner and the segment moved, hugging and
    pushing as a slide does;
  - inward, **Deform** rebuilt the corner from short 45-degree and straight pieces at the cursor, **Scale** kept the
    corner's shape and moved it along the segment, the 45-degree piece shrinking into the pad, and **Smooth** made the
    corner an arc. The page adds that Smooth also makes arcs outward in Rounded.
- **Seen again at four depths, 2026-12-26** (25, 50, 75 and 100 mil inward, then past the pad at the 45-degree
  segment's far end, the action changed with `Space` in mid-drag): **Deform** takes the corner to the cursor, the
  45-degree segment cut at the cursor's height, a straight piece to the cursor and a 45-degree piece back to the run;
  past the pad, the route leaves the pad straight at the pad's height, then turns 45 degrees. **Scale** keeps the
  corner's angle and slides it along the 45-degree segment while the run moves parallel to follow the cursor, pushing
  neighbors. **Smooth** puts an arc tangent to both segments, which do not move; its radius grows with depth and it
  does not pass through the cursor; past the pad it starts at the pad and hardly changes.
- **Smooth in the other hugging styles, 2026-12-26** (`Shift+Space` in mid-drag): one press from Mixed gave straight
  45-degree steps, the same shape as Deform; two gave an arc much like Mixed's; three were back at Mixed. The names
  were not shown on screen: by the page's list (Mixed, Rounded, 45 Degrees), the stepped one is *inferred* to be
  45 Degrees and the arc one Rounded.

*Built: the slide and the break (#1086).* A press within half a track's width of a segment's end drags the corner
(`PNS::DRAGGER::startDragSegment`, `DM_CORNER`), and a press anywhere else on it slides it (`DM_SEGMENT`), as
Altium's do; a slide keeps the joints at the segment's ends, so a lone segment with free ends slides as three. A press
on the center handle of the one selected straight track breaks it:

- **Where.** A straight, unlocked track of no differential pair, at least 48 screen pixels long, selected before the
  press, pressed within 6 screen pixels of its exact center (`CENTER_BREAK::BreaksOnPress`,
  `pcb/router/center_break_handle.h`). A shorter segment, an arc, a pair's track or a locked one slides or drags as
  before, and so does a track the press itself selects. A locked track dragged with its lock overridden slides too: it
  showed no handle.
- **The press point.** The rule judges where the button went down, not where the pointer is when the drag starts, which
  is past the drag threshold and so off the handle. The selection tool knows the point, and knows whether the selection
  was made before the press: only then does it send the point with the drag action. `EDIT_TOOL::Drag` passes it on to
  the router's drag as `INLINE_DRAG_PRESS`. A drag from a key or a menu carries none, and slides.
- **An unselected track** slides only with the left button set to drag any item. With the default, drag selected items,
  the same motion draws a selection box, as before.
- **The dot.** The handle is drawn on the center of the one selected track that a press there would break
  (`CENTER_BREAK_HANDLE_ITEM`), and not for a hover selection: a right-click on an unselected track selects it for its
  menu, and that track was not selected by choice. A light dot 5 pixels across in the point editor's handle color,
  inside a ring 2 pixels wide, #1a1a1a around a light dot (Jonny, 2026-12-26: "Darken the ring"), so the whole mark is
  9 pixels across. On a light background the dot is inverted to dark and its ring is white (#ffffff), by calculation
  3.3:1 against the dark look's selected-track colors; every theme the program ships has a dark board, so no shipped
  theme shows that ring.
- **The break.** `ROUTER_TOOL::InlineDrag` passes `DM_BREAK`; the dragger splits the segment at a quarter of its length
  from each end (`DRAGGER::BREAK_POINT_FRACTION`, measured from Altium's screen) and drags the middle piece, which
  `LINE::dragSegment45` joins to the fixed ends at 45 degrees. The middle piece is held at least a track width long
  however far it is dragged, and a drag back onto the line leaves the one segment and puts down nothing.
- **Obstacles: Kictium's highlight mode, where Altium differs.** The break neither hugs nor pushes. Colliding items are
  highlighted while dragging, up to the release; a release over a collision is not put down (the segment springs back
  whole) unless the routing settings allow DRC violations. Altium put it down with the violation showing.
- **Undo and cancel.** The break is one commit, one undo step; a canceled drag leaves the segment whole.

Tests: `PnsCenterBreak` (`qa/tests/pcb/test_pns_center_break.cpp`), which also holds the start-point choice, and the
UI case `case_route_center_break.py` (`ui_route_center_break_selected` and `_unselected`), from real presses. The
vertex actions on `Space` are #523, at their place in the plan.

[altium-modify]: https://www.altium.com/documentation/altium-designer/modifying-existing-routes-pcb?version=21

### 4.8 Glossing, optimization and retracing

**Altium.** Glossing runs as the route is laid and during slides, at Off, Weak or Strong, stepped by `Ctrl+Shift+G`
(D, [interactive]); holding `Ctrl+Shift` suspends it (D). It can gloss the neighbors a route disturbed (D).
`Ctrl+Alt+G` glosses the selected routes; Retrace Selected lays them again at the rules' current width and gap (C).

**Kictium now.** The effort is `ROUTING_SETTINGS::OptimizerEffort`, stepped by `ROUTER_TOOL::CycleGlossEffort`.
`Ctrl+Alt+G` is `ROUTER_TOOL::OptimizeSelected`, which optimizes selected tracks and skips pairs ("Differential pairs
can't be optimized as individual lines", in its body). There is no retrace: after a width rule changes, tracks are
resized through the global track and via edit dialog, which does not move them to keep clearance.

**Gap.**

- Retrace. *Every board (the rules always change after routing has begun); medium*: for each selected line, take the
  rule width, set it, and let the shove resolve what no longer fits.
- Gloss for pairs. *Occasionally; large* (R21).
- Neighbor gloss and suspend-while-held. *Occasionally; small each, no issue proposed* until asked for.

**R8. Retrace Selected.** The selected routes take the width the rules give them now (and a pair its gap), pushing
neighbors as Shove would, as one undo step; what cannot be made legal is left and listed. *Done when:* a router-level
test widens a track beside a neighbor and the neighbor moves, a blocked case is reported, and the command sits where
`altium-style-history.md#pcb-sequences` puts it in the Route menu.

*Built (#522), for single tracks; pairs since #1094.* Route > Retrace Selected (`U` `C`, `pcb.InteractiveRouter.RetraceSelected`, and in
the track's right-click menu beside Gloss) is `ROUTER::RetraceSegments`:
- **What changes.** Each selected segment takes the width the rules give it where it lies, so a rule area or a layer
  rule gives each part of a track its own width. The width narrows as well as widens. Only the selected segments
  change.
- **How.** Consecutive selected segments of one track that take the same width are laid again as one run, with the
  shove pushing neighbors aside. A run is kept only if the shove leaves it where it was, it still meets what it met
  at each end, and nothing it laid or moved collides. All kept runs are one commit, one undo step; nothing is
  committed when nothing changed.
- **What is left and listed.** These stay as they were and are left selected, and the info bar gives the reason:
  locked segments, locked neighbors (never pushed), arcs, a run with no room, and a run that an earlier run's shove
  moved (run Retrace Selected again to retrace it where it is now).
- **A differential pair (#1094).** A selected segment of either member lays the whole pair again, both members from
  pad to pad (or via), at the width and gap the rules give the pair where it starts (`PNS::RelayPair`). Each coupled
  segment moves away from its partner, or toward it, by half the change in pitch, so the pair's center line stays and
  the coupling holds through every corner: a corner's new point is where its two moved segments meet. Where a member
  leaves the pair for its pad, the segment keeps its line and its end slides along it. A member coupled right to its
  end keeps that end and reaches the new pitch through a 45° jog there. The two members are shoved as two heads at
  once and kept only if neither moves, both still meet what they met, and nothing collides, the members with each
  other included. A pair is laid again whole or left whole: a blocked pair is listed as having no room, and one whose
  members would fold at the new gap (a short inner 45° stretch turned round) as "in a differential pair that would
  fold at its new width and gap". A member with no partner coupled beside it is retraced as a single track. Pairs
  with arcs are left, as single tracks with arcs are.

Checked in Altium Designer 21.7.2 on Windows, 2026-12-24: Retrace Selected is on its Route menu under Gloss Selected,
with C underlined (`U` `C`). It sets a selected segment to the width rule's preferred width, changes only the selected
segments, and leaves a segment that cannot fit as it was, with no message. Whether it shoves movable neighbors was not
seen: the blockers in the check were vias. Kictium shoves them, and selects and explains what it leaves.

Tests: `PnsRetrace` (router level) and the menu tree's `U` `C` row; manual checklist 5.13.

### 4.9 Live DRC feedback while routing

**Altium.** The router does not let a route cross a clearance boundary in the obstacle-avoiding modes; `Ctrl+W`
shows those boundaries while routing (D, [routing], [interactive]). Online DRC checks enabled rules as the design
changes and marks violations on the board (D, [drc]). It obeys the clearance, width, via style and pad entry rules
(D); the full list of rules it enforces while routing is (C).

**Kictium now.** In Shove and Walk around the router is legal by construction for clearance, width and holes; in
Highlight collisions it marks what it hits. The clearance outline of the route in hand is a display option
(`pns_kicad_iface.cpp`, the `m_Display.m_TrackClearance` switch); in the profile `Ctrl+W` starts routing, and inside a
route it now shows or hides that outline (R7 stage 1, below), where before it fixed the route as a click does. An online check runs after each committed edit when switched on
(`PCBNEW_SETTINGS::m_OnlineDrc`, off by default) and the heads-up display can show violation lines
(`HEADS_UP_STATE::violationLines`).

**Gap.**

- `Ctrl+W` in the route. *Every route on a dense board; small* for the route's own outline, *medium* to draw the
  boundaries of the obstacles as well, which is what tells a person whether a gap is passable before trying it.
- Rules the router does not enforce (length limits, via count, anything a custom rule expresses beyond clearance and
  width) are seen only after the commit, and only with the online check on. *Every board with such rules; medium.*

**R7. `Ctrl+W` shows clearance boundaries while routing.** Stage 1: toggles the outline of the route in hand for
the session. Stage 2: draws the clearance boundary of the obstacles near the cursor for the net being routed.
*Done when:* stage 1 has a key test and a view test; stage 2 has a test of the boundary set for a fixture and its
redraw time on a large board is measured and stated. Stage 1 is built (#516): `Ctrl+W` in a route flips, for the rest
of the session, whether the route in hand (its tracks and vias) shows its clearance outline, starting from what the
display option shows; items being dragged keep to the option (`ShowsClearance`). A press that lands back on what the
option shows clears the choice, so the option decides again. The choice is kept with the routing settings' session
choices, since the router's interface is made anew each time the tool starts. `P` `T` and the toolbar's button run
the same action, so in a route they flip the outline too. The view test is qa_pcb's `RouteClearanceKey`, the key test
the UI case `ui_route_clearance_key`.

**R14. A live count for the rules the router does not enforce.** While routing, the heads-up display shows the
violations the route in hand would add for the rules enabled for the online check, at the pace of the check, not of
the mouse. *Done when:* a length-limit rule and a via-count rule each raise the count in a test, and routing frame
time with the check on is measured against off, in alternating pairs.

### 4.10 Length while routing, and length tuning

**Altium.** `Shift+G` shows a gauge while routing and while tuning: the routed length as a number, a slider for the
estimated length (routed plus the straight line to the target), and marks for the minimum, maximum and target; it
needs a length or matched-length rule (D, [interactive], [tuning]). Tuning patterns are accordion, trombone and
sawtooth (D). The target is typed, taken from another net or pair, or taken from the rules, the tightest
combination winning (D). In the command, `,` and `.` change the amplitude, `3` and `4` the spacing, `1` and `2` the
miter, `Space` the corner style (D). A pattern stays an object that can be selected, resized, moved and restyled
(D). Signal length counts the height of vias (D); whether pin package length is counted in tuning is (C).

**Kictium now.** The routing line has the net's length and the segment's (`HEADS_UP_ROUTE::netLength`,
`segmentLength`), toggled by `Shift+G`; it does not know the rule's limits. Tuning is KiCad's: single track, pair
and pair skew, as generator objects that stay editable (`generators/pcb_tuning_pattern.cpp`), with rounded or
chamfered corners (`pns_meander.h:MEANDER_STYLE`). The target comes from the length, net chain length and skew
constraints, in length or in delay, or from the pattern's own settings when the rules are overridden (the block that
evaluates `LENGTH_CONSTRAINT` and `SKEW_CONSTRAINT` in `pcb_tuning_pattern.cpp`). The amplitude, spacing and miter
keys are bound (`altium-style.md#routing`). `Shift+A` in a route finishes it and hands over to the tuner.

**Gap.**

- The routing line says a length and not whether it is in range. *Every route on a net with a length rule; small*:
  the tuner already shows how to ask the rules.
- The heads-up length and the tuner's disagreed in a check recorded in #218 (49.94 mm against 46.13 mm). Not a bug:
  the heads-up measured the whole net and the tuner one path through it, and the difference was exactly a 3.81 mm
  stub off the path (#218, measured on the board of that check).
- Target from another net. *Occasionally; small.*
- Trombone and sawtooth. *Occasionally; large each.* No issue proposed until a board needs one.

**R11. The routing line shows length against its target.** When a length or skew rule applies to the net, the line
shows minimum, target and maximum beside the routed and estimated lengths, and says short, in range or long; for a
pair it shows both members and their difference against the allowed skew. The line says what DRC will say: it
measures the net as DRC's length check does, the route's own copper included as the commit will make it, and judges
it with DRC's own functions; its limits are the tuner's, from the same block of code. It judges on the estimate (the
routed length and the straight line on to the pad the route is heading for) until the route reaches that pad, and on
the routed length from then on, and says which. *Done when:* the heads-up model has unit tests for the three states
either side of each limit and at it, and for the pair; the line just before a route's commit equals DRC's measure just
after it on a two-pad net, a branched net, a net with vias (and a via joining two of four layers), a pad-to-die length
and a pair; and the line equals the tuner on a two-pad net. On a branched net the line and the tuner rightly differ by
the branches, as in #218. Each rule is judged in its own domain, as DRC judges it, even where the tuner takes a chain
rule's; a pair's members are each judged by their own length rule, and the line names the other member when it is out
of range; a skew is judged only where DRC compares the pair's two members (the rule says within_diff_pairs, or covers
no other net), and otherwise shown with its limits and no verdict; a skew rule DRC ignores gives none. Two things the
line does not see: copper that the commit's loop removal takes away (a path being replaced, a stub left dangling) is
counted until the commit, and a rule on a net chain alone shows no verdict, since the tuner derives each net's share
of it only while tuning. Two approximations, both small: a pair's estimate to its pad takes the straight line from the
first member's head for both members, and in looking for a third net under a skew rule one item stands for each net.
(#519)

**R16. Tuning target from a picked net or pair.** *Done when:* the tuner's settings take a target from a clicked
net and a test covers it.

### 4.11 Routing several tracks at once

**Altium.** Interactive Multi-Routing routes a set of selected nets together, started from their selected pads;
`B` and `Shift+B` change the spacing and `C` sets it to the minimum (C, summary only). ActiveRoute lays out many
selected connections at once on the enabled layers, optionally along a drawn guide; it places no vias (D,
[activeroute]).

**Kictium now.** Nothing lays several tracks together. What exists nearby: Route Selected routes the selection one
connection after another by hand (`ROUTER_TOOL::RouteSelected`), its "Attempt Finish Selected" variant tries each
with `ROUTER::Finish`, Spread Tracks spaces selected tracks evenly (`ROUTER_TOOL::SpreadTracks`,
`pns_tracks_spreader.cpp`), and several segments drag together (`MULTI_DRAGGER`).

**Gap.** A bus has to be routed one track at a time. *Every board with a bus or a connector; large* as a true
multi-head placer. A cheaper first stage exists.

**R17. Route a bus by following a lead track.** Stage 1: with several pads or connection lines selected, the person
routes the first by hand; each further net is then laid beside it at clearance (or the chosen spacing) on the same
side, using Walk around against the track just laid, and stops where it cannot continue for the person to finish.
Stage 2, separate and large: all heads move together under the cursor. *Done when (stage 1):* a fixture with eight
pads in a row routes to eight pads elsewhere from one hand-routed lead, in a router-level test, as one undo step
per track or one for the set as #300 decides.

ActiveRoute, pin swapping during routing and the autoroute conflict modes are out of scope (decision 3).

### 4.12 Differential pairs

**Altium.** A pair is defined by name suffix, by a directive or by hand (D, [pairs]). Clicking either net starts
both (D). Width and gap come from the pair routing rule; `3` cycles width and `Shift+6` the gap (D). The same
conflict modes and corner styles apply, arcs included (D). A key toggles the via arrangement at a layer change (C).
Lengths of both members are shown in the pair's properties (D); a dedicated mismatch readout is (C).

**Kictium now.** `DIFF_PAIR_PLACER` routes pairs found by net-name suffix, in the three modes, at 45 degrees only,
with one via arrangement (#218 records why `5` is not built). Width and gap come from the rules
(`updateSizesAfterRouterEvent`), stepped by `Shift+B` and `Shift+6`. The heads-up line shows the gap and its source.
Pairs cannot be optimized after the fact (`OptimizeSelected`). Skew is tuned with the skew pattern.

**Gap.**

- The pair's two lengths and their difference while routing: part of R11. *Every pair; small.*
- A pair whose nets are not named by the suffix convention cannot be routed as one. *Occasionally; medium* (a pair
  table beside the suffix match).
- Arcs, gloss and retrace for pairs. *Occasionally; large.*

**R18. Define a pair by hand.** Two nets chosen in a dialog route as a pair whatever their names. *Done when:* the
pair lookup honors a stored pair list with a unit test, and the pair router starts from either net.

**R21. Pairs as lines the optimizer understands** (gloss, retrace and arc corners for pairs). Recorded; large; after
question 1.

### 4.13 Fanout

**Altium.** Fanout commands exist for a component, a net class of pads and the whole board, with options, and a
fanout rule (C throughout: the page was reached only through a summary).

**Kictium now.** None. The only fanout in the router is the optimizer's tidy-up of tracks leaving a pad
(`pns_optimizer.cpp:OPTIMIZER::fanoutCleanup`). Via stacks and via stitching exist as generators
(`generators/pcb_via_stack.cpp`, `pcb_via_stitch.cpp`).

**Gap.** Every surface-mount pad that needs another layer gets a stub and a via by hand. *Every board with a fine
pitch part; medium* for a per-component dog-bone fanout laid through the router so that the rules hold; *large* for
ball grid escape routing.

**R12. Fan out a component.** For the selected footprint, each surface-mount pad with a net and no track gets a short
stub and a via, sized and placed by the rules, outward from the part's center, skipping pads where no legal via
fits and saying which; power pads and signal pads can be chosen separately. One undo step. *Done when:* fixture
tests on a two-row package and a four-sided package pass a full rule check afterwards, and the skipped pads are
reported.

**R23. Ball grid escape.** Recorded; large; not before R12 has been used.

### 4.14 Undo

`Backspace` takes back the last committed stretch in the route (Altium (D); Kictium `ROUTER::UndoLastSegment`, also
reached by `Ctrl+Z` and `Delete` in `performRouting`). What one `Ctrl+Z` undoes after a route is #300 and is not
restudied. Every command proposed here states its undo step in its "Done when".

### 4.15 Anything else a hand router meets

- **Responsiveness.** "Frictionless" includes the route keeping up with the hand on a large board. The route loop
  already throttles interface updates for this reason (`performRouting`, `UI_UPDATE_INTERVAL_GUARD`). Nothing was
  measured for this study, so nothing is claimed. *Every route if it is slow; small to measure.*
- **Selecting a route to act on it.** Altium: `Tab` widens a selected segment to its connected run, `Ctrl+H`
  selects connected copper (C). Kictium: `Ctrl+H` is bound to `SelectConnectedCopper`, and Unroute Selected and
  Unroute Segment exist (`PCB_ACTIONS::unrouteSelected`, `unrouteSegment`). `Tab` widening the selection is not
  bound. *Every board; small.*
- **Centering a track between two pads.** Altium has it as an advanced option (C). Kictium: none. *Occasionally;
  medium.* No issue proposed.
- **Pad entry.** Altium has rules for the angle and distance of the first corner from a surface-mount pad (D).
  Kictium has the router's "smart pads" (`ROUTING_SETTINGS::SmartPads`) with no rule behind it. *Occasionally.* No
  issue proposed until a board shows a bad entry.

**R13. Measure the route's frame time.** A benchmark that replays a recorded cursor path through the router on a
large board in each mode and reports the time per move (median and worst), naming the machine and date. *Done when:*
the benchmark is in `qa/`, its first figures are in this document, and any figure worse than one display frame has an
issue.

#### R13 baseline: the router's time per mouse move

The benchmark is `pns_frame_benchmark` (`qa/tools/pns/pns_frame_benchmark.cpp`; its header comment says how it works).
It loads a board, builds a `PNS::ROUTER` with no window and no view, replays a fixed cursor path through
`ROUTER::Move()` and times each call. The path is a seeded random walk (0.1 mm per move on a 0.025 mm grid, gentle
turns and now and then a 45 degree corner) from evenly spaced start pads (routing) or track segments (dragging),
chosen by sorted position; the program prints a checksum of the whole path, and every run below printed the same one
(video `15b01c89fdca0d03`, Jetson `6e263e937ffa4c48`). It is not a ctest entry: the large board takes about 18
minutes a run. To run it:

```
ninja pns_frame_benchmark        # needs -DKICAD_BUILD_QA_TESTS=ON -DKICAD_BUILD_PNS_DEBUG_TOOL=ON
pns_frame_benchmark --board demos/jetson-agx-thor-baseboard/jetson-agx-thor-baseboard.kicad_pcb
```

Run it on a quiet machine, at least three times, with `--scenarios` listing the modes in a different order each
time, and compare the runs. Each run is 4 repetitions of 6 routes of 150 moves per scenario (3,600 timed moves a
scenario) after 2 uncounted warm-up routes.

**What it measures, and what it does not.** `ROUTER::Move()` only: the router's work for one move. The view update,
snapping and heads-up display are not in it, so a real frame costs at least this much. The cursor is in free space (no
end item is passed). The routing settings are the defaults, track width 0.25 mm, one layer (the pad's). A figure here
is a floor for the frame, not the frame.

**Machine and date.** Linux, 13th Gen Intel Core i9-13900HX, 32 threads, build type RelWithDebInfo (clang 20,
`-O2`), 2026-12-08. The machine was shared with other sessions: no `ninja` was running at any of the 5-second samples
during the six runs, and the load average was 1 to 3.5 (on 32 threads). It was not an idle machine; the runs agree
with each other closely, which is the evidence it was quiet enough.

Milliseconds. Each cell is the lowest and highest of three runs (the pooled figure over all 3,600 moves of a run).
"Over a frame" is the share of moves slower than 16.7 ms (60 Hz).

The boards: the Jetson AGX Thor baseboard demo (1,125 footprints, 25,386 tracks and vias) and the video demo (189
footprints, 8,740 tracks and vias).

| Board | Scenario | Median | 95th percentile | Worst | Over a frame |
|---|---|---|---|---|---|
| Jetson baseboard | route, shove | 5.40 to 5.52 | 243 to 252 | 8,887 to 8,987 | 36 to 37% |
| | route, walk around | 2.15 to 2.24 | 57 to 59 | 506 to 529 | 20% |
| | route, highlight collisions | 0.199 to 0.204 | 0.47 to 0.49 | 4.7 to 7.4 | 0% |
| | drag, shove | 26.5 to 27.2 | 205 to 218 | 867 to 890 | 60 to 61% |
| | drag, walk around | 13.3 to 13.6 | 383 to 397 | 459 to 483 | 50% |
| | drag, highlight collisions | 0.91 to 0.94 | 131 to 135 | 171 to 180 | 33% |
| Video demo | route, shove | 3.06 to 3.09 | 68.8 to 69.1 | 319 to 321 | 17% |
| | route, walk around | 2.67 to 2.76 | 43 to 45 | 108 to 110 | 29 to 33% |
| | route, highlight collisions | 0.046 to 0.048 | 0.23 to 0.24 | 0.8 to 6.0 | 0% |
| | drag, shove | 4.92 to 4.97 | 58.0 to 58.2 | 576 to 671 | 26% |
| | drag, walk around | 1.79 | 7.4 to 7.6 | 140 to 147 | 2% |
| | drag, highlight collisions | 0.342 to 0.350 | 1.16 to 1.19 | 1.9 to 16.7 | 0% |

The spread of the median across the four repetitions inside one run is within 5% on the video board and 15 to 30%
on the large board for shove (route-shove 4.84 to 6.21 ms, drag-shove 23.2 to 30.4 ms in the worst run; the slow
moves are few and large). Between runs the pooled median differs by under 4% for every scenario except drag-shove
and drag-highlight on the large board (up to 8% and 14%). A change of a median smaller than those figures is inside
this baseline's noise. The worst move varies more (the video board's drag-shove worst moved from 576 to 671), so the
worst is a warning, not a figure to compare.

**Worse than one frame.** Medians: only dragging a segment in shove mode on the large board (about 27 ms). 95th
percentiles: every scenario except routing in highlight mode on both boards, dragging in highlight mode and
walkaround on the video board; the large board's drag-highlight p95 (131 ms) is the surprise, since its median is
under 1 ms. Routing in shove mode has a worst move near 9 seconds on the large board, in all three runs. These
are the figures that need issues. Also: in drag-shove and drag-walkaround the router reported a failed move (no valid
result for that cursor position) for 56% (shove) and 33 to 35% (walk around) of moves on the large board, and 42%
(shove) on the video board; the walk is random and heads into copper, so that share belongs to this path, not to the
router, but the time of a failing move is real time the hand waits.

#### R13 after #544 and #545: the same benchmark, before and after

Four changes to the router, one cause each (the pull request for #544 and #545 gives the profiles):

1. **The clearance of a dragged copy was cached by its address.** The traces a drag moves are copies held by an item
   set, made anew on every move, and their pairs went into the long-lived cache, which only grew: every pair missed,
   and every node the drag deleted scanned the whole cache to clear it. They now go into the cache keyed by net,
   layers, kind and board item (and are not cached when a rule's condition depends on geometry).
2. **The optimizer tested a bypass against the world before the constraints.** The constraints are cheap and turn
   most bypasses down, and both tests are pure, so testing the constraints first passes the same bypasses. A corner
   count limit that counted the corners of a copy of the line for every bypass, and accepted every count, no longer
   counts.
3. **A probe's clearance was keyed by its end points.** The segments the router builds to test a path missed the
   cache at every new position and evaluated the design rules again against every obstacle. The end points are now
   in the key only when a clearance rule can read geometry (a geometry function, or a measured property such as a
   coordinate or a size). This was the 9-second move: the walkaround of the solids before a shove returned a
   335-point line around a field of 0402 capacitors, and optimizing it tried 83,562 bypasses, each evaluating the
   rules afresh.
4. **The walkaround assembled a cluster's bounding box it never used.** Making the box assembled the whole line of
   every track the cluster touched; only the shove's area limit reads it.

Every move's result is unchanged in the four scenarios whose results do not depend on time (each move is
fingerprinted; the same fingerprints with every change). In one run of every scenario, every cache hit (61.6
million on the video board, 288.8 million on the Jetson) returned what a fresh evaluation of the rules returned.
Route-shove and drag-walkaround give different results from run to run on the same binary even with the wall-clock
limits lifted, so for them the check is the regression suite and the cache check, not the fingerprint. (#548 found
why and fixed it: below.)

**Method.** Each binary ran one repetition of every scenario (900 timed moves a scenario), in three rounds with the
baseline and the changed binary alternating, the order reversed in the middle round. Linux, 13th Gen Intel Core
i9-13900HX, RelWithDebInfo, 2026-12-08; no `ninja` running at the start or end of any run, load average 0.6 to 1.4.
Each cell is the lowest and highest of the three runs, before and after. The baseline here is the router before the
four changes, measured in the same rounds; it agrees with the table above.

| Board | Scenario | Median | 95th percentile | Worst | Over a frame |
|---|---|---|---|---|---|
| Jetson | route, shove | 4.80-5.11 → 3.80-3.89 | 220-225 → 198-202 | 8,832-8,894 → 1,412-1,445 | 35-36% → 29-30% |
| | route, walk around | 2.12-2.18 → 1.27-1.28 | 54.8-55.3 → 48.5-49.0 | 487-492 → 435-442 | 19-20% → 18% |
| | route, highlight collisions | 0.19-0.22 → 0.086-0.105 | 0.47-0.48 → 0.19-0.21 | 1.6-1.7 → 0.28-0.40 | 0% |
| | drag, shove | 26.4-27.5 → 18.0-18.3 | 196-219 → 122-124 | 857-880 → 330-374 | 57-58% → 53% |
| | drag, walk around | 13.0-13.1 → 2.7-3.6 | 379-387 → 337-342 | 424-440 → 356-364 | 50% → 47% |
| | drag, highlight collisions | 0.84 → 0.118 | 111-120 → 10.4 | 125-132 → 23.3-23.6 | 33% → 0.2% |
| Video | route, shove | 2.90-2.98 → 1.32-1.39 | 65.8-66.2 → 50.9-51.8 | 304-309 → 1,029-1,033 | 17% → 13% |
| | route, walk around | 2.68-2.71 → 2.13-2.16 | 43.7-44.1 → 35.3-36.0 | 104 → 81-82 | 28-29% → 18-19% |
| | route, highlight collisions | 0.046-0.047 → 0.029-0.030 | 0.21-0.22 → 0.15-0.16 | 0.60-0.66 → 0.26-0.30 | 0% |
| | drag, shove | 4.78-4.85 → 2.78-2.84 | 56.7-57.8 → 45.5-46.1 | 135-578 → 139-141 | 26% → 24% |
| | drag, walk around | 1.72-1.73 → 0.39-0.41 | 7.0-7.1 → 4.95-4.98 | 137-141 → 121-136 | 2% |
| | drag, highlight collisions | 0.33 → 0.068 | 1.2-1.3 → 0.129 | 1.6-1.7 → 0.37-0.38 | 0% |

**Still over a frame, and why.**

- *Route, shove, worst move (Jetson 1.4 s).* The shove time limit (1 s) bounds only the shove's main loop. The
  walkaround of the solids before the shove, and the optimizer of the line it returns, are outside it, and so is the
  walkaround the router falls back to when the shove gives up. The worst move now is that optimizer on the same
  335-point line (1.39 to 1.41 s of the 1.43 s); the next worst are shoves that run to the 1 s limit and then fall
  back (about 1.07 s). Keeping every move under the limit plus a frame means giving those stages a share of one
  budget, which changes what the router produces when the budget runs out: a design decision, not a fix.
- *Route, shove, video board worst (305 ms before, 1,030 ms after).* The same move (route 4, move 134) ends with the
  same result in both, but after change 3 its shove runs to the 1 s limit instead of stopping early. The cache check
  above shows no clearance changed, so the shove took a different course for another reason: the router's results
  depend on more than its inputs (below), and change 3 changes what memory the rules allocate. Since #548 the move
  takes about 100 ms before and after change 3 (below).
- *The 95th percentiles of route and drag in shove and walkaround mode*, and drag-shove's median on the large board,
  are the shove and walkaround algorithms doing their work: the shove's main loop, its walkarounds of solids and the
  world queries they make. Faster now, not under a frame.

**The router was not deterministic.** On the same binary and the same path, route-shove and drag-walkaround gave
different results from run to run, with the wall-clock limits lifted and with address randomization off. The first
difference came at a move of 4 to 13 ms, far from any limit. #548 found the cause and fixed it (next section).

#### R13 after #548: the same result on every run

**The cause, proved.** The router kept three orders that came from memory addresses, and acted on each of them. A
trace of every collision query (the head, every obstacle found in the order the set held them, the choice made) on
the Jetson board, route shove, route 0, limits lifted, found them one after another, each the first difference left
once the one before was fixed:

1. **A set of obstacles was ordered by the addresses of the head and the item.** The nearest of equally near
   obstacles is the first in the set, the collision check returns the first one found, and a cluster is grown breadth
   first in set order, so the order the walkaround goes round its hulls in followed the allocator. In eight runs of
   one binary, three gave other results from move 114 on; up to move 114 every query in every run had the same inputs,
   and at move 114 a query from the hole of a via found the same two track segments, listed in either order.
2. **The spatial index was loaded, and a branch's changes listed, from sets hashed by address.** The R-tree's shape
   follows the order of loading, and a query with a count limit stops at the first collisions it meets; the shove
   removes the head's segments from a branch in the order its changes are listed (from move 13: the same four
   segments removed in a different order).
3. **The virtual vias were made while walking a map hashed by each joint's net handle**, a pointer: before the first
   move, the same virtual vias added to the index in a different order.

**The fix.** Every item takes a serial number when it is made, a copy included; the router makes its items in the
same order on every run, so the numbers are the same on every run. A set of obstacles orders by the item's number,
then the head's; the index loads, and a branch lists its changes, in the order items were made; the virtual vias are
made in order of position, layer and diameter, then the number of the first item at the joint. The order of making
is the one key every item has; a geometric key would need it to break ties anyway. Nothing the router decides
changes, only which of equal candidates comes first.

**The check.** Five runs of every scenario on both boards, address randomization on, limits lifted: every move's
fingerprint the same in all five, in all six scenarios. With the normal limits, five runs each: the same, in all six
scenarios on both boards (on this machine no limit cut a move short differently between runs; a limit that does
still makes a move's result depend on time). The trace of every query for route 0 above was identical byte for byte
in eight runs. The router regression suite passes, and three new unit tests cover the serial numbers and the order.

**What changed, and was it worse.** Compared with three runs of the router before the fix (limits lifted), the moves
whose result differs:

| Board | Scenario | Moves changed (of 900), against each run before | Failed moves before → after | Routed length |
|---|---|---|---|---|
| Jetson | route, shove | 8, 37, 1 | 0 → 0 | head 6,244-6,295 mm → 6,295 mm; shoved 89,205-89,724 mm → 89,205 mm |
| | drag, walk around | 82, 88, 81 | 314-316 → 283 | equal on the moves that succeed in both |
| Video | route, shove | 14, 4, 10 | 0 → 0 | head 5,695-5,755 mm → 5,755 mm; shoved 66,446 mm → 66,446 mm |
| | drag, shove | 0, 0, 1 | 377 → 377 | unchanged |

Every other scenario: no move changed. Each total after the fix is within the range of the runs before, and in
route-shove equals one of them. Drag-walkaround on the Jetson board fails 31 to 33 fewer moves, which is why its total
length is higher (44,140 mm against 37,372-37,774 mm).

**The video board's slow move (route 4, move 134).** At the shove's 1 s limit after change 3 of #544 and #545, about
100 ms before it, with the same result in every run. Full runs of the video board with the normal limits, the
binaries alternating, every run with no build running at its start or end and a load average of 1.6 to 2.3 (the speed
rounds below included):

| Router | Move 134, each run (ms) |
|---|---|
| after change 2 | 97, 100, 102, 108 |
| after change 3 | 149, 152, 163, 1,062 |
| after all four changes (#544 and #545) | 138, 141, 1,032 |
| after change 2, with #548 | 99, 102, 110, 113 |
| after #544, #545 and #548 | 84, 85, 85, 86, 87, 94, 100 |

Change 3 is not what made the move slow: the same binary took 149 to 163 ms in three runs and 1,062 ms in a fourth,
and the router after all four changes did the same. The move's time followed the order of equal obstacles, so the
allocator's addresses, and change 3 changed what memory the rules allocate; all three runs of the table above took
the slow course. With the limits lifted the router before #548 took 351 ms in one run and 22.3 s and 22.5 s in two
others, with the same result. With the order fixed the move takes about 100 ms after change 2 and after all the
changes.

**Speed.** Measured the way the tables above were: each binary ran one repetition of every scenario (900 timed moves
a scenario), in three rounds with the router before #548 (after #544 and #545) and the router after it alternating,
the order reversed in the middle round, with the normal limits. A Linux machine with an i9-13900HX, RelWithDebInfo,
2026-12-08; no build or test running at the start or end of any run, load average 1.9 to 2.3 (two runs that broke
that rule were run again alone). Each cell is the lowest and highest of the three runs, before and after.

| Board | Scenario | Median | 95th percentile | Worst | Over a frame |
|---|---|---|---|---|---|
| Jetson | route, shove | 3.81-4.18 → 3.63-3.79 | 196-221 → 187-200 | 1,434-1,510 → 1,483-1,509 | 29-30% → 26-27% |
| | route, walk around | 1.28-1.30 → 1.29-1.32 | 49.0-55.4 → 43.2-48.9 | 440-450 → 400-436 | 17-18% |
| | route, highlight collisions | 0.077-0.100 → 0.087-0.094 | 0.19-0.21 → 0.20-0.21 | 0.29-0.50 → 0.28-0.38 | 0% |
| | drag, shove | 18.2-21.9 → 17.0-19.3 | 115-165 → 112-135 | 380-410 → 293-357 | 53-55% → 51-53% |
| | drag, walk around | 6.04-6.31 → 6.05-6.47 | 345-352 → 384-404 | 357-370 → 401-425 | 47% |
| | drag, highlight collisions | 0.12 | 10.5 → 10.4 | 23.6-24.0 → 23.3-24.0 | 0% |
| Video | route, shove | 1.41-1.45 → 1.42-1.44 | 52.0-55.3 → 50.0-52.6 | 182-1,032 → 183-189 | 13% |
| | route, walk around | 2.14-2.18 → 2.06-2.17 | 36.4-37.1 → 35.3-35.8 | 83.3-84.0 → 81.5-85.8 | 18-20% → 18-19% |
| | route, highlight collisions | 0.029-0.030 → 0.029 | 0.16 → 0.16-0.17 | 0.28-0.33 → 0.26-0.27 | 0% |
| | drag, shove | 2.88-2.89 → 2.84-2.85 | 45.4-46.8 → 48.0-56.6 | 505-579 → 470-472 | 24% → 24-25% |
| | drag, walk around | 0.40-0.43 → 0.39-0.41 | 5.09-5.11 → 5.05-5.12 | 126-131 → 121-129 | 2% |
| | drag, highlight collisions | 0.067-0.069 → 0.067-0.070 | 0.13 → 0.13-0.14 | 0.38-0.39 → 0.37-0.43 | 0% |

Most of it is the same within the spread of the runs. The video board's worst route-shove move is move 134 (above),
now 183 to 189 ms in every run. Two figures are worse, both in the tail and both only after other scenarios have run:

- *Drag, walk around, Jetson: 95th percentile and worst up 10 to 17%.* The moves behind both are the failing drags of
  route 5 (moves 70 to 125), which fail in every run before and after with the same result: about 340 ms each before,
  about 395 ms after. Moves under 300 ms are 2 to 6% faster after. Run alone (that scenario only), those moves take
  the same time before and after (medians of 310 and 306 ms), and a profile of each run shows the same functions in
  the same shares (the walkaround's line geometry, about 70%), none of the fix's code among them.
- *Drag, shove, video: 95th percentile up 5 to 20%,* with the same result for every move. Run alone, three
  alternating pairs: 47.4-51.4 ms before, 48.3-51.2 ms after.

What makes the same moves slower after the earlier scenarios have run, with the same results, is not yet found; the
state those scenarios leave (memory, caches) is the place to look.

#### R13 after #549: one time budget for the whole move

**The change.** The routing setting `shove_time_limit` (1 s by default, the name kept) is now the budget of a whole
step of the router: a mouse move, or a click, key or change of size that routes again. The router starts one deadline
when the step starts, and every stage reads it: the walk around the solids before a shove and its optimizer, the
shove, the walk around the router falls back to when the shove fails, and the optimizer passes after them. A stage
that finds the deadline passed ends as it ends at its own limit:

- the shove fails as when it runs out of iterations (checked before each iteration, and inside one before each
  attempt to shove a line round the head and each hull it walks round), and leaves the world as it was;
- a walk around stops as at its iteration limit, or in the middle of a cluster as at the cluster's timeout, with the
  path it has walked;
- assembling a cluster of obstacles stops with the cluster it has;
- an optimizer pass stops with the line as far as it has improved it; every change it kept was checked.

No stage looks at the clock except to stop, so a move that finishes inside the budget gives the result it gave before.
The stages share the budget in the order they run, and none keeps time back for a later one: a shove that uses the
whole budget leaves the fallback walk none, and the move returns what the walk has at once (a shorter head, or the
route where the move found it). Keeping a share of the budget for the fallback is the alternative; it would cut the
shove short on moves where it would have succeeded.

A second change made the time after the deadline short. The rule resolver cleared a removed item's entries from its
clearance and hull caches by scanning both caches whole, 2 to 8 ms a scan on the large board, three scans or more a
move; deleting the branch of a shove that ran out of time took up to 48 ms. Each entry is now also listed under its
items, and only those entries are removed (in every call on one run of each board, a full scan after the removal
found nothing left).

**Method.** As for #548: each binary ran one repetition of every scenario (900 timed moves a scenario), in three rounds
with the router before (after #548) and after alternating, the order reversed in the middle round, with the normal
limits. A Linux machine with an i9-13900HX, RelWithDebInfo, 2026-12-08; no build or test running at the start or end
of any run, load average 0.9 to 2.3 (a run that broke that rule was run again). Each cell is the lowest and highest of
the three runs, before and after; the last column counts the moves that ran out of the budget, the same in each run
after.

| Board | Scenario | Median | 95th percentile | Worst | Over a frame | Out of budget |
|---|---|---|---|---|---|---|
| Jetson | route, shove | 3.61-3.91 → 1.76-1.94 | 184-207 → 149-159 | 1,467-1,476 → 1,009-1,023 | 26-28% → 21% | 15 |
| | route, walk around | 1.27-1.32 → 1.15 | 43.4-44.1 → 43.8-44.9 | 395-446 → 414-446 | 17% → 17-18% | 0 |
| | route, highlight collisions | 0.072-0.084 → 0.085-0.110 | 0.19-0.21 → 0.19-0.24 | 0.28-0.46 → 0.27-0.35 | 0% | 0 |
| | drag, shove | 16.7-20.7 → 13.3-15.7 | 108-135 → 114-129 | 315-350 → 361-386 | 50-55% → 47-50% | 0 |
| | drag, walk around | 3.71-6.33 → 4.25-7.07 | 384-406 → 386-416 | 403-429 → 398-464 | 47% | 0 |
| | drag, highlight collisions | 0.116-0.121 → 0.117-0.119 | 10.2-10.6 → 10.2-10.4 | 23.1-24.8 → 23.1-23.6 | 0% | 0 |
| Video | route, shove | 1.37-1.42 → 1.20-1.27 | 49.9-51.1 → 48.9-52.1 | 181-194 → 183-192 | 13% | 0 |
| | route, walk around | 2.04-2.10 → 2.02-2.10 | 35.1-35.8 → 34.9-35.5 | 81.2-81.5 → 79.4-81.1 | 17-18% → 17-19% | 0 |
| | route, highlight collisions | 0.028-0.029 → 0.029-0.035 | 0.16-0.17 | 0.32-0.50 → 0.28-0.33 | 0% | 0 |
| | drag, shove | 2.69-2.80 → 2.70-2.72 | 47.4-50.6 → 38.8-39.7 | 468-483 → 468-472 | 24% → 23-24% | 0 |
| | drag, walk around | 0.393-0.397 → 0.385-0.398 | 5.02-5.05 → 4.95-4.96 | 121-132 → 122-142 | 2% | 0 |
| | drag, highlight collisions | 0.066-0.067 → 0.065-0.067 | 0.131 → 0.127-0.128 | 0.37-0.41 → 0.37-0.40 | 0% | 0 |

The worst route-shove move on the Jetson board falls from 1.47 s to the budget. Its median and 95th percentile fall
too: that is the caches, which every move scanned. The drag scenarios' worst moves on the Jetson board are within the
spread of earlier sets of rounds (drag-shove's worst was 346-381 → 343-375 in a first set, the same binaries but for
the shove's checks inside an iteration); no move of theirs comes near the budget.

**How long after the deadline a move ends.** The moves that run out of the budget are 15 moves of route 4 on the
Jetson board, the same moves in every run. They end 0.6 to 11.6 ms after the deadline, with one exception: move 70
ended 23.3 ms after it in one run of the three, and 9.4 to 11.6 ms after it in eight other runs (two in the rounds, six
of route 4 alone). The rest after a deadline is rolling the failed shove back (5 to 11 ms on this board), which the
move cannot skip: it puts the world back as the move found it. So the budget plus one frame holds in 8 of 9 runs of
the move; the one run over it is not explained.

**What they returned.** Every one of the 15 moves returned a route; none failed, before or after. Before, each ran its
shove to the 1 s limit (or, in two, past it) and then ran the fallback walk outside any limit:

- *Moves 27 to 74 (13 moves).* Before: 1.04 to 1.23 s, the walk's head 1.9 to 2.1 mm. After: 1.000 to 1.011 s, the
  head 0 to 0.97 mm (the walk had little or no time left), the shoved tracks the same (30.6 mm).
- *Move 96.* Before: 1.47 s, a head of 18.7 mm and 11.31 mm of tracks shoved. After: 1.001 s, no head (the route
  where the move found it) and 11.52 mm shoved.
- *Move 107.* Before: 1.45 s, the shove succeeding late, a head of 17.9 mm and 11.31 mm shoved. After: 1.001 s, the
  shove failing at the deadline, and the walk's head of 17.3 mm with nothing shoved.

The moves of route 4 after the first of these (moves 27 to 149) start from a different route, so their results
differ too (52 of the 108 that did not run out of budget). The route ends where it ended before, with the same 14.45 mm
head, but now walked round the tracks the router used to shove (11.31 mm of them), as at move 107.

**The check.** Every move that finished inside the budget before, and was not in a route after a move that ran out of
it, gives the same fingerprint after, in all six scenarios on both boards, in all three rounds (777 moves of the
Jetson board's route-shove, 900 of every other scenario). With the limits lifted (`--no-time-limits` and the advanced
timeouts raised), every move of every scenario on both boards gives the same fingerprint before and after. The router
regression suite and the PNS unit tests pass; four new tests show a stage starting after the deadline does not run:
the optimizer leaves the line as it was, the walk around stops without walking, the shove fails and leaves the world
as it was, and a step started inside another keeps the outer step's deadline.

**R20. `Tab` on a selected track selects its route, then its pads and pours, as Altium's does.** *Done when:* the key is
in the profile with a key test and a selection test.

*Built (#521, then #1095 and #1101).* `Tab` idle is Select Next, `pcb.InteractiveSelection.SelectNext`
(`altium-style.md#in-command-keys` says how it sits beside each command's own `Tab`), as Altium's key table names it:
Select Next, "Selects next topology connected" (`PLPCB:NextTopologySelection`). Checked in Altium Designer 21.7.2 on
Windows, 2026-12-24, with one segment of a routed connection selected: the first press selected the whole connection's
tracks from one end to the other, the second added the pads at its ends, and the third returned to the one segment, so
the presses cycle. No press selected the whole net, though the net had four nodes. Kictium's Select Next does the same:
- **The cycle.** From the selection the cycle began with: the first press selects every track of its route, the second
  adds the route's pads and the pours its tracks and vias touch, the third drops those pours, and the fourth returns to
  where the cycle began. A stage that changes nothing is passed over, so with no pour the third press already returns,
  and a selection changed between presses begins a new cycle from it.
- **Where the route goes and ends.** The first press goes through every pad, junction and via where a track continues
  (`PCB_SELECTION_TOOL::STOP_AT_ROUTE_END`), so it ends at the pads where none does, at loose ends and at a pour, and
  a loop is taken once. A via is part of the route like a track: it is selected with the tracks and the route goes on
  from it on its other layers (the issue and what was seen of Altium say nothing of vias; this is our choice). A track
  that ends inside a pad, off the pad's position, continues the pad's route. A pad or via that the selection filter
  leaves out is not selected and does not end the route.
- **Which pours.** One whose fill is connected to a track or via of the route, as Altium's second press added what
  the tracks lead into. A pour that only a pad of the route sits in is not taken: a through-hole ground pin would bring
  in every plane it passes, and a delete after the second press would take the planes with it. Another pour of the
  same net that the route does not touch is not taken, nor is a teardrop. That is our choice: the board checked had no
  second pour on the net.
- **What was seen.** Checked in Altium Designer 21.7.2 on Windows. With a stub off the middle of a segment
  (2026-12-25), the first press selected the tracks on all three sides of the junction, tracks only, and the second
  added the pads. On a route that runs from pad to pad through five through-hole pads in a row and on to a two-pin
  connector, its far end a thinner track leading into a copper pour (2026-12-25, twice, and again on 2026-12-26), the
  first press selected every track through all five pads, the second added the pads and the pour, the third dropped
  the pour, and the fourth returned to the one segment.
- **The whole net** is not a stage of `Tab`, as in Altium: it is Select All Tracks in Net (`S` `N`), and the last stage
  of Select/Expand Connection (stock `U`).

Tests: `SelectNext` (`qa/tests/pcb/test_select_next.cpp`) and the key case
`TabIsSelectNextIdleAndIsTheCommandsOwnInOne` (`test_routing_keys_profile.cpp`).

## 5. The ordered plan

Frictions met on every route first, then every board, then the occasional; within each, smallest first. R13 is
first because every later claim about speed needs its baseline.

| Order | Issue | Gap | Frequency | Size |
|---|---|---|---|---|
| 1 | R13 | No measurement of the route's frame time | every route | small |
| 2 | R3 | No heads-up line while sliding a track or via | every route | small |
| 3 | R1 | `Shift+R` cannot reach "ignore", and the picture lags the key | every route | small |
| 4 | R7 (stage 1) | `Ctrl+W` clearance boundaries in the route | every route | small |
| 5 | R2 | `Shift+R` has no effect on a drag in hand | every route | small to medium |
| 6 | R4 | `Ctrl`+click finishes only easy targets | every route | medium |
| 7 | R11 | Length shown without its target; heads-up and tuner disagree | every board | small |
| 8 | R5 | What loop removal covers is unknown | every board | small |
| 9 | R20 | `Tab` does not select a selected track's connection and pads | every board | small |
| 10 | R8 | No Retrace Selected | every board | medium |
| 11 | R9 | Adding a corner needs three commands | every board | medium |
| 12 | R12 | No component fanout | every board | medium |
| 13 | R6 | Width changes at the click, not at the rule area's boundary | every board | medium |
| 14 | R14 | Rules beyond clearance and width are checked only after the commit | every board | medium |
| 15 | R7 (stage 2) | Obstacles' clearance boundaries | every board | medium |
| 16 | R17 (stage 1) | A bus is routed one track at a time | every board | large |
| 17 | R10 | Via type keys `6` and `8` | occasionally | small |
| 18 | R16 | Tuning target from a picked net | occasionally | small |
| 19 | R15 | Arc radius keys | occasionally | medium |
| 20 | R18 | A pair defined by hand | occasionally | medium |
| 21 | R19 | Follow a contour | occasionally | medium to large |
| 22 | R21 | Gloss, retrace and arcs for pairs | occasionally | large |
| 23 | R22 | Any angle with Shove and Walk around | occasionally | large |
| 24 | R23, R17 (stage 2) | Ball grid escape; true multi-head routing | occasionally | large |

Items 2 to 5 touch the same two loops (`performRouting`, `performDragging`) and the heads-up model, so they are
built one after another, not side by side. Items 6, 10, 12 and 13 are independent of each other and of those.

## 6. Decisions

Taken for the owner, each reversible.

1. **Order by friction per route, not by parity.** *Why:* his words judge the result by ease while routing; a
   feature that Altium has and a hand router meets once a year waits behind a key that fails daily.
2. **Everything is built on the existing router; no second router.** New behavior goes where it belongs, in the tool
   layer or in the router's algorithms; Kictium no longer rebases on KiCad, so there is no merge cost to design
   around. *Why:* the push-and-shove core is the part that already works well, and a second router would have to
   earn the same trust from nothing.
3. **Out of scope:** ActiveRoute-style batch routing, autoroute conflict modes, and pin swapping during routing.
   *Why:* they are not hand routing.
4. **Nothing marked (C) is built to until it has been seen on screen.** *Why:* the documentation was read in part
   and a summary is not a source.
5. **Every proposed issue is proven at the router or model level** (`qa/tests/pcb` once #457 lands), with one row
   added to `manual-ui-checklist.md` for what only a person can judge. *Why:* a routing behavior that is tested only
   by hand regresses at the next change to the router.
6. **Performance claims wait for R13.** *Why:* no figure was measured for this study.
7. **Undo, the open keys and component moving stay in #300, #218 and #205.**

## 7. Questions for the owner

Answered by the owner on 2026-12-22, each as recommended, so the plan's order stands: single tracks before pairs and
matched lengths; 45 degree corners as the working style, with R15, R19 and R22 in the last group; and bus routing's
stage 1 (R17) built in its turn, with stage 2 judged after using it. The questions as they were put:

1. **What do your boards need first: single tracks, or pairs and matched lengths?** Recommendation: single tracks
   first, as the plan has it, with pairs and tuning limited to the small items (R11, R16) until the every-route list
   is done. If that is wrong, R18 and R21 are late and a board with many pairs stays slower to route than it should.
2. **Do you route with arcs or at any angle?** Recommendation: assume not; keep 45 degree corners as the working
   style and leave R15, R19 and R22 in the last group. If that is wrong, R15 moves into the every-route group and
   R22, the largest item here, needs a design of its own.
3. **Is bus routing by a lead track (R17, stage 1) worth having before true multi-track routing?** Recommendation:
   yes, build stage 1 and judge stage 2 after using it. If that is wrong, stage 1 is thrown away when stage 2 lands,
   at the cost of one medium-to-large piece of work.

## 8. Altium claims that most need an on-screen check

In the order the plan needs them:

1. What `Shift+R` does during a slide and a via drag, and the exact list and order of modes in the cycle (R1, R2).
2. What the heads-up display says while sliding (R3).
3. When `Ctrl`+click succeeds and what it does when it cannot (R4).
4. The sub-options for loops with vias, antennas and keeping the wider route (R5; the code part is answered, see R5).
5. What `Ctrl+W` draws while routing: the route's own boundary, the obstacles', or both (R7).
6. What `Space` and the middle handle do while dragging a segment (R9). Checked 2026-12-25 and 2026-12-26 (see R9):
   the center handle breaks the segment, a drag elsewhere on it slides it, and `Space` changes the vertex action
   (Deform, Scale, Smooth), which acts on a dragged corner, seen at four depths. Smooth in the other hugging styles is
   seen too, the style names inferred. Closed.
7. Retrace Selected: what it changes and what it leaves (R8), and its letter in the Route menu. Checked 2026-12-24
   (see R8); whether it shoves movable neighbors is still open.
8. `Tab` on a selected track (R20): what each press selects. Checked 2026-12-24 and 2026-12-25 (see R20): the
   connection's tracks through junctions and through pads in a row, then its pads (and a pour it leads into, which the
   next press drops), then back to the segment; built to the first and last (#1095).
9. The fanout commands, their options and what they leave on the board (R12).
10. The names of the five corner styles, and the multi-routing spacing keys (R15, R17).
