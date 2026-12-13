# The front panel

`plugin/PanelData.h` holds every position, in millimetres from the plate's top left corner, about
+-1 mm. The plate is 482.6 x 43.66 mm (1U).

How it was measured:
- **Across the panel**: a 1280 x 720 frame of a video of a racked unit (sources.md, Recordings),
  the knob row at about 2.57 px/mm. The frame's keystone is taken out with the plate's two ends as
  measured lines (left x = 17 + 0.081 (y - 315), right x = 1264 - 0.119 (y - 330), in frame pixels),
  each feature's x read as its share of the plate's width at its height. The plate's top and bottom
  (y 310 and 417) give 2.432 px/mm down.
- **The left cap's legend and screws**: a listing photo that sees the left end squarely (the panel
  209 to 397 px tall there, 4.31 px/mm down). It puts the legend about 1.7 mm higher than the video
  frame does; the photo is the closer and squarer view, so its heights are used, the frame's widths.
- **Details** (the knob's pointer, the button, the icons above it, the rocker, the stripes' stair):
  listing photos, sized to the measured features beside them.
- **Legends**: each one's ink box, the letters fitted to it (Nimbus Sans for the panel's Helvetica,
  fonts/README.md).
- **The end caps' stripes**: 16 bars at a 2.63 mm pitch, each thinning from about 78 % of its pitch
  at the plate's end to 10 % at its inner end; the inner ends form a stair (the top six bars 84 mm
  from the end, the next three 83, the bottom seven 80), mirrored on the right.
- **Colours**: the plate's black anodising, the caps' blue (sampled #1F4574 to #24497E), the print,
  the red FUNCTION cap. Units with red caps also exist; the measured unit's blue is drawn.

The artwork places' boxes are the marks' measured ink: the model legend (4.0-58.0, 16.2-31.4), BBE
PROCESS (208.9-245.0, 4.6-7.6), the logo with its (R) (448.5-477.3, 15.8-27.0).
