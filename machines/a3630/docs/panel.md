# Alesis 3630: the panel

How the hardware view was measured. The numbers are in `docs/panel.json`, from
`tools/panel/measure.py`. Everything is in mm: the origin is the front's top-left corner (the left
ear's outer edge), x runs to the right and y down. Knob angles are in degrees from 12 o'clock,
clockwise.

## The photos

Alesis's own press photos (`docs/sources.md`; private copies in `private/a3630/docs/photos/`):

- **Front:** `alesis-3630compressor_front_lg.jpg` (1200 x 750), straight on.
- **Rear:** `alesis-3630compressor_back_large.jpg` (1200 x 750), straight on.

`plap-3630-review.jpg` is the same front shot at a smaller size.

## Scale

**Front:** the 19 in panel (482.6 mm) spans x 17-1183 px, so 1167 px gives 2.418 px/mm. Its 1U
height (44.45 mm, 107 px) gives 2.41 px/mm.

The camera stood a little to the left, so channel B's LEDs, separators and knobs come out 1.7 %
closer together than channel A's. A perspective map with the panel's two ends fixed,
x = p u / (1 + q u), takes that out. It is fitted so that channel B's separators and LEDs are
channel A's moved by one offset, and leaves 0.47 mm rms.

The knob tops stand about 15 mm proud and show 1.3 % further from the photo's middle than the print
under them. Each knob is therefore drawn at its scale's centre, where its ticks are symmetric, not
where its top shows.

**Rear:** the chassis spans x 78-1100 px and y 316-417. Taken as the 430.9 mm between the front's
ears, that gives 2.372 px/mm. Positions are in mm from the chassis' left end.

## What was measured

- **Front, per channel:**
  - the seven knobs: centre, diameter 10.9 mm, the printed ticks and their labels at their angles;
  - the four switches: cap 8.8 x 3.9 mm, with their legends;
  - the boxed legends and the separators;
  - the GR, I/O and GATE LED rows: pitch 4.52 mm, diameter 3.0 mm;
  - the bracket rules under the LED rows.
- **Front, whole panel:**
  - the ears with their slots;
  - the POWER rocker;
  - STEREO LINK;
  - the maker's logo box: 23.67 x 4.2 mm at x 46.22, y 1.0.
- **Colours:** each part's tone, the legend ink and the LED colours, sampled from the front photo
  (`panel.json`, "colours"). There is one photo, so each tone comes from one shot.
- **Rear:**
  - the chassis;
  - the six jacks (OUTPUT, SIDE CHAIN, INPUT per channel; 15.5 mm nuts, 6.6 mm holes);
  - the two IN/OUT LEVEL switches with their bracket legends;
  - the power inlet;
  - the logo box: 48.1 x 8.8 mm.

  The rear is drawn flat and straight on.

## What the user supplies

The Alesis logo is a brand mark. It is not drawn from the repo: it is the "maker" place of the
artwork (`artwork/a3630/maker.svg` or `.png` in the ROM folder), drawn in the logo boxes on the
front and rear, and left empty without it.

## What works

- **Front:** every knob, switch and LED, and POWER.
- **Rear:** the two IN/OUT LEVEL switches, and the two SIDE CHAIN jacks: a click puts a plug in
  (a round boot with its cable, drawn plain) or takes it out. OUTPUT and INPUT are drawn only: the
  host's routing does their job.
