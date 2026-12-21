# Altium-authored schematic references

Made in Altium Designer 21.7.2 from its defaults, for #940. They are format references, not designs: what Altium
itself writes, against which the Altium schematic writer's records are checked (`test_altium_schlib_writer.cpp` and
`test_altium_schdoc_writer.cpp`).

- `ref-one-symbol.SchLib`: one symbol, Component_1, with a filled rectangle body, two passive pins (0 and 1), a line,
  a quarter arc and a filled triangle polygon.
- `ref-one-symbol.SchDoc`: that symbol placed once, and one wire.
- `ref-two-part-symbol.SchLib`: one symbol, Component_1, in two parts: part A with a rectangle and pin 2, part B
  with a rectangle and pin 4, and pin 3 in part zero, the part whose pins every part carries.
