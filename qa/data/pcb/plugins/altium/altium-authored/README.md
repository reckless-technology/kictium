# Altium-authored PCB references

Made in Altium Designer 21.7.2 from its defaults, for #940. They are format references, not designs: what Altium
itself writes, against which the Altium PCB writer's records are to be checked (#943).

- `ref-one-footprint.PcbLib`: one footprint, PCBComponent_1, with Altium's default through-hole pad at the origin
  (numbered 6 by the editor's counter, as the pad record shows).
- `ref-two-tracks.PcbDoc`: a new default board with two horizontal top-layer tracks of the default width, with no
  components and no nets.
- `ref-turned-text-and-body.PcbLib`: one footprint, PCBComponent_1, with one default through-hole pad, a Top Overlay
  string turned 180 degrees (ROTATION 180.0, not mirrored), and an extruded 3D body made with Altium's tool, from a
  3-point outline on Mechanical 1.

The writers' tests that read them: `AltiumPcbLibWriter` (`test_altium_pcblib_writer.cpp`) and `AltiumPcbDocWriter`
(`test_altium_pcbdoc_writer.cpp`), through `altium_authored_reference.h`.
