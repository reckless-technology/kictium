# Several footprint models per symbol (design note, #303)

Nothing here is built yet: this note is for deciding. Altium lets one schematic symbol carry several footprint models
and choose one; Kictium's symbol editor shows a symbol's models in its Editor pane (Altium-style note, #symbol-editor).
It asks what Kictium should store for that, what reads it, and what changes.

## What Altium does

Recorded in Altium Designer 21.7.2 (#303, answers to question 10):

- A symbol's **implementation list** holds its models. Each footprint model (`MODELTYPE=PCBLIB`) names a footprint, a
  PCB library (any library, one by name, or one by path), an optional pin map, and an `ISCURRENT` flag.
- One symbol took two footprint models, and the Editor pane listed both, **without marking the current one**.
- The current one is chosen in the **Properties panel**: the Parameters list has a Footprint row whose value is a
  drop-down of the symbol's footprint models.
- The PCB Model dialog (Add Footprint, or Edit... on a row) has the name with Browse... and **Pin Map...**, the
  library choice, and a preview.

## What Kictium already has

KiCad's pin-map work (KiCad issue 2282) gives a library symbol an ordered list of **associated footprints**
(`ASSOCIATED_FOOTPRINT`, `include/pin_map.h`): each names a footprint `LIB_ID` and, optionally, a named pin map from
the symbol's `PIN_MAP_SET`. It is already in the library file and read across the program:

- **Library file** (`associated_footprints`, `sch_io_kicad_sexpr_parser.cpp` and the writers): stored per symbol as
  `(footprint "<lib_id>" (map "<name>"))` entries.
- **Derived symbols** (`GetEffectiveAssociatedFootprints`): inherited from the parent together with the pin maps, as
  one bundle.
- **A placed symbol** (`activeAssociatedFootprint`, `sch_symbol.cpp`): the **Footprint field picks the active entry**
  by `LIB_ID`; when it matches none, the first entry's pin map applies.
- **Pins and the netlist** (`sch_pin.cpp`, `conn_facts.cpp`): the active entry's pin map turns pin numbers into pad
  numbers.
- **Footprint matching** (`symbolPinMapsBindFootprint`, `eeschema.cpp`): a footprint bound by an entry matches the
  symbol even when the field names another.
- **The symbol chooser** (`panel_symbol_chooser.cpp`): associated footprints are listed first, past the pin-count
  filter.
- **Symbol Properties > Pin Maps** (`panel_symbol_pin_map.cpp`): edits the list and the maps.
- **ERC** (`erc.cpp`) reads it; **Update Symbols** (`dialog_change_symbols.cpp`) keeps a placed symbol's list when
  its pin maps are kept.
- **Database and HTTP libraries** fill it from their records.
- **Save as an older version** (`sch_downgrade.cpp`) drops it, as older versions cannot read it.

So the list **is** Altium's set of footprint models, and the Footprint field **is** its current one. No new storage is
needed.

## What is missing

1. **The Editor pane lists only the Footprint field.** It should list every associated footprint, with the Footprint
   field's entry first. Add Footprint appends an entry (and fills the Footprint field when it is empty), Remove takes
   the chosen entry away, Edit... replaces its footprint, and a Pin Map... command opens the Pin Maps page on it.
2. **Nothing chooses the current footprint from the list.** The Properties panel's Footprint row (for the library
   symbol in the symbol editor, and for a placed symbol in the schematic editor, per variant where variants override
   it) should offer the associated footprints as a drop-down, keeping its text entry and chooser button for any other.
3. **The Altium importer keeps the last footprint model, not the current one.** For a SchLib, `ParseImplementation`
   writes every `PCBLIB` implementation into the Footprint field in turn, so the last one listed wins whatever
   `ISCURRENT` says. It should write every model into the associated footprints and the current one into the Footprint
   field. (For a SchDoc it already takes only the current one.) Altium's pin maps (`MAP_DEFINER` records) are skipped
   today and could later become named pin maps.
4. **The Altium export writes only the Footprint field** (`altium_writer_common.h`), as the one current
   implementation. It should write each associated footprint as an implementation, with `IsCurrent` on the Footprint
   field's.

## What does not change

- **The file format**: the list is already written and read.
- **The netlist, the PCB update and the board**: they read the Footprint field, as now; the pin map was already the
  active entry's.
- **The other exporters, the BOM and the fields table**: they read the Footprint field.

## Decisions for the owner

1. **Use the associated footprints as Altium's footprint models** (recommended: it is stored, inherited and read
   already), or add a separate list of alternates beside them (a file-format change and a second list that would
   overlap the first).
2. **Mark the current model in the Editor pane?** Altium does not. Kictium could show the Footprint field's entry first
   and in bold so the pane and the Properties drop-down agree at a glance (recommended), or follow Altium exactly.
3. **Removing the current model**: empty the Footprint field (Altium's likely behavior, unconfirmed), or make the next
   entry current (recommended: a symbol with models left should keep one).

## Risk

The active entry falls back to the **first** entry when the Footprint field names a footprint that is not in the list:
the first entry's pin map then applies to a footprint it was not written for. This is today's behavior; the Properties
drop-down would make such a mismatch rarer, and the Editor pane could flag a Footprint field that is not in the list.
