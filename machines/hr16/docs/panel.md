# The panel

`panel.json` is the top panel in mm, origin the case's top-left corner. Measured by
`tools/panel/measure.py` from two straight-on photos (`private/hr16/docs/photos`):

- `hr16-top-mess.png` (a museum's overhead shot, nearly orthographic: its two pad rows line up to a
  pixel) for the geometry: the case (777 x 943 px), the plates' edges, the pads (a 69 x 45 px grid),
  the label strips, the LCD's opening, the slider slots, the logo's and the badge's boxes.
- `hr16-top-afz6533805.jpg` (sharper, some keystone) for the keys and LEDs, mapped onto the first by
  a homography fitted on the 16 pads, the LCD's opening, PLAY and RECORD (1.06 px RMS, 0.36 mm).
- The scale: that photo's LCD prints its characters at 25.55 px a character and 35 px a character's
  height: a standard 16 x 2 module's 3.55 mm pitch and seven 0.7 mm dot rows give 7.20 px/mm both
  ways; through the map, 2.947 px/mm in the first photo. The case: 263.7 x 320.0 mm. No published
  dimension was found to check it against.
- Rows and columns of keys are the means of the measured ones (spread under 0.8 mm).
- The case's colour by face, not by plate: the upper face (to the fold at 115.7 mm, where the slope
  changes) and the lower one are each one tone in both photos, rails and plates alike; the upper
  face 1.5-1.9 times the lower's level (it catches the light), each falling a little from back to
  front (the museum photo's left rail: 120 to 114, 70 to 60).
- The upper plate is a lid, hinged at the back and lifted by the hood; under it, on its underside
  and on the deck, the maker's instruction card (a dealer's photo of an HR-16:B, open). Drawn
  closed: the card is the maker's text, not ours to reword.
- The hood over the display: as wide as its opening (911-1129 px in the museum photo, 74 mm; the
  sharp photo agrees), the upper face's lip to 116.4 mm, the shadow under it to 120.8, its lit inner
  face to 126.9.
- The keys' legends: on the sharp photo, 2.45 mm cap height (digits 3.15, two lines 2.2 at a 3.2 mm
  pitch), black on every key, PLAY and RECORD too; Helvetica Neue Bold Italic squeezed to 0.655 of
  its width matches the printed widths of 14 keys within 3 %.
- The HR-16:B is the same panel (`hr16b-top-afz3134517.jpg`): its colours, its wider logo and its
  narrower tagline.
- The rear: the jacks' order and labels from `hr16-rear-afz6618034.jpg`, spaced at 7.53 px/mm (its
  housing taken as 245 mm: approximate), drawn flat.

Brand marks: the HR-16 (or HR-16:B) logo with its stripes, and the Alesis wordmark in the badge the
panel draws, are the user's artwork (`artwork/hr16/name`, `artwork/hr16/maker`).
