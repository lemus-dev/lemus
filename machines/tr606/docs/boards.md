# The boards in SERVICE: `boards.json`

SERVICE draws the TR-606's three boards (`plugin/HardwareService.cpp`) from `boards.json`, made by
`private/tr606/tools/boards/make_boards.py` from the service notes' component-side drawing (p.6,
Jan. 6, 1982: SUB BOARD OP3126-060, MAIN BOARD OP3126-050, SWITCH BOARD OP3126-040).

- **Registration.** Page pixels map to panel millimetres by the six level pots: their inner rings
  fitted on the page (VR2-VR7, rms under 0.4 mm against the knob centres of `panel.json`), one scale
  for both axes (11.56 px/mm: the drawing is about 1:1). The rotary switches, TEMPO, VOLUME and the
  step keys then land within 1.5 mm of the panel's.
- **Layout.** As the notes draw them: the sub board behind the main board, the switch board in front
  of it (in the unit it lies under the key strip, over the main board's front). Its keys and LEDs are
  drawn this far (`switch_fold_mm`) below their panel places.
- **Small parts** (resistors, capacitors, diodes, transistors): placed where the drawing prints their
  designators, upright where the label is. The labels were read off the page by macOS's text
  recognition, every tile three ways round; a designator read only once with other text in line
  with it is left out (a vertical "R155" read as "R1"). 285 of the drawing's parts are placed; the
  rest are left out rather than guessed. Transistors are drawn with their flats to the front (the
  drawing's flats aren't read).
- **Big parts** (ICs, pots, rotary and slide switches, jacks, the trimmers, the CPU clock's coil,
  the regulator, the connector strips to the switch board): placed by hand from the page.
- **Values** come from the netlists (`core/netlists`, their `.param` defaults: the printed parts).
  Parts no netlist has (the CPU board's, the switch board's) show no value and no colour bands.

- **No copper.** The boards are plain mask, with no tracks: real or none, and none are made up
  (decided 2026-12-03).
  No legend either (designators, board names): no photo of a real board shows one.

The positions are facts read off the drawing; Roland's artwork itself (tracks, legend) is not in
Lemus. The page and the work files stay in `private/tr606/tools/boards`.
