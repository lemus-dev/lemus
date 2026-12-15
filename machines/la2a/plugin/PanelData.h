// The front panel of a grey Teletronix LA-2A, measured from a straight-on photo of serial 286
// (private/docs/photos/reverb-99255188-sn286-grayface-front-2.jpg, 1500 x 1000): the 19 in rack panel
// spans 1405 px, so 2.912 px/mm (the 5.25 in height gives 2.917, 0.2 % apart). mm from the panel's
// top-left corner, x right, y down; degrees from 12 o'clock, clockwise. docs/panel.md has the
// readings; #286's meter-zero knob is an owner's addition (photos/README.md), drawn here as the
// screwdriver pot it replaced, at its place.
#pragma once

namespace la2apanel {

struct Rect {
	float x0, y0, x1, y1;
	float w() const { return x1 - x0; }
	float h() const { return y1 - y0; }
	float cx() const { return (x0 + x1) / 2; }
	float cy() const { return (y0 + y1) / 2; }
};
struct Pt {
	float x, y;
};

constexpr float kWidth = 482.6f, kHeight = 133.35f; // 19 x 5.25 in
constexpr Rect kFace{25.8f, 0.7f, 456.7f, 130.2f};   // the hinged front, between the ears
constexpr Rect kHinge{25.8f, 130.2f, 456.7f, 133.6f};
// the ears' slots, open to the outer edge (two each side)
constexpr float kSlotY[2] = {38.5f, 95.8f};
constexpr float kSlotW = 10.3f, kSlotH = 4.8f;

constexpr Pt kThumbscrews[2] = {{45.7f, 11.0f}, {437.8f, 10.0f}};
constexpr float kThumbscrewD = 10.3f;
constexpr Pt kScrews[5] = {{287.8f, 24.0f}, {38.8f, 123.3f}, {173.4f, 123.3f}, {308.4f, 123.3f}, {444.7f, 123.3f}};
constexpr float kScrewD = 4.8f;

// Artwork places (the brand marks, from the user's own files): the TELETRONIX ENGINEERING CO. logo
// with its stripes, the model legend, and the logo on the meter's face.
// Each box is its mark's measured ink (UX round 3: the stripes' ends and the meter logo's lower stripe
// had been left out, so a file fitted to its box came out up to 2.6 mm off).
constexpr Rect kPlaceMaker{47.55f, 22.32f, 164.93f, 45.61f};
constexpr Rect kPlaceModel{123.96f, 37.79f, 155.09f, 40.95f};
constexpr Rect kPlaceMeterLogo{222.92f, 64.13f, 259.77f, 74.91f};

// Printed legends: the text and its measured ink box (UX round 3: found by pixel, the capitals 3.1 mm
// tall; read by eye before, they were 0.8-1.7 mm too tall).
struct Legend {
	const char *text;
	Rect ink;
};
constexpr Legend kLegends[7] = {
	{"LEVELING AMPLIFIER", {119.8f, 29.9f, 161.1f, 32.6f}},
	{"GAIN", {134.6f, 114.7f, 145.3f, 117.8f}},
	{"PEAK  REDUCTION", {326.6f, 114.4f, 363.0f, 117.8f}},
	{"GAIN  REDUCTION", {389.4f, 18.2f, 426.9f, 21.3f}},
	{"OUTPUT  +  10", {367.1f, 25.1f, 397.0f, 28.2f}},
	{"OUTPUT  +  4", {420.3f, 25.1f, 447.8f, 28.2f}},
	{"POWER", {400.4f, 104.1f, 415.2f, 107.1f}},
};
constexpr Legend kLegendOn{"ON", {404.5f, 75.2f, 410.7f, 78.3f}};

// The VU meter: bezel, window (the cream face), the zero screw's hole below. The scale, measured
// on the face (docs/panel.md, "The meter's face"): the arc's centre and radius (its marks found along
// it), the percentage dots' radius, and the needle's angle at each share of 0 VU's deflection. The
// needle swings linearly in volts, but this face's marks crowd at the low end (-20 VU at 10 % sits
// 5 degrees from 20 %, 100 % 8 from 90 %), so the angle is read from the marks, not a straight law.
constexpr Rect kMeterBezel{191.3f, 27.5f, 290.2f, 84.9f};
constexpr Rect kMeterFace{200.9f, 36.7f, 281.6f, 76.2f};
constexpr Pt kMeterPivot{241.54f, 95.83f};
constexpr float kMeterArcR = 43.06f, kMeterDotR = 41.2f;
struct MeterMark {
	float share, deg; // of 0 VU's deflection; degrees from 12 o'clock
};
// 0 is the needle at rest (half a degree under -20 VU: the photo's unpowered needle sits on that
// mark); past +3 VU (1.413) the last step's slope runs on to the pin.
constexpr MeterMark kMeterMarks[] = {{0.0f, -44.8f}, {0.1f, -44.3f},   {0.2f, -39.1f},   {0.3f, -35.7f},   {0.4f, -30.1f},
                                     {0.5f, -23.7f}, {0.6f, -17.4f},   {0.7f, -9.4f},    {0.8f, -3.6f},    {0.9f, 3.7f},
                                     {1.0f, 12.1f},  {1.122f, 21.5f}, {1.259f, 30.3f}, {1.413f, 43.7f}};
// The dB marks: the major ones numbered (black to 0, red above; each number's measured ink box), the
// minor ones at -6, -4 and +-0.5.
struct MeterNumber {
	const char *text;
	float vu;
	Rect ink;
};
constexpr MeterNumber kMeterNumbers[11] = {
	{"-20", -20, {205.2f, 59.1f, 212.3f, 61.6f}},
	{"-10", -10, {211.5f, 54.8f, 217.2f, 57.3f}},
	{"-7", -7, {218.1f, 52.2f, 221.8f, 54.2f}},
	{"-5", -5, {222.6f, 49.3f, 227.2f, 51.6f}},
	{"-3", -3, {230.9f, 47.3f, 235.2f, 49.6f}},
	{"-2", -2, {235.8f, 47.0f, 240.4f, 49.3f}},
	{"-1", -1, {242.4f, 47.3f, 245.5f, 49.3f}},
	{"0", 0, {250.4f, 47.6f, 253.0f, 50.5f}},
	{"+1", 1, {255.8f, 50.2f, 259.3f, 52.5f}},
	{"+2", 2, {261.8f, 53.3f, 266.4f, 55.9f}},
	{"+3", 3, {270.2f, 59.9f, 274.7f, 62.5f}},
};
constexpr float kMeterMinorVu[4] = {-6.0f, -4.0f, -0.5f, 0.5f};
constexpr float kMeterTickMajor = 2.85f, kMeterTickMinor = 1.6f;
constexpr float kMeterArcW = 0.5f, kMeterRedW = 1.3f; // the black arc's stroke; the red band's
// The percentage scale: a dot each 10 % from 20, numbered 40-100 underneath.
constexpr float kMeterDotD = 1.0f;
constexpr Legend kMeterPercents[4] = {
	{"40", {219.8f, 62.2f, 223.5f, 63.9f}},
	{"60", {227.5f, 58.2f, 231.8f, 60.2f}},
	{"80", {237.2f, 56.5f, 241.2f, 58.5f}},
	{"100", {247.5f, 57.3f, 253.3f, 59.3f}},
};
constexpr Legend kMeterTitle{"VU  LEVEL  INDICATOR", {222.6f, 41.9f, 260.4f, 44.2f}};
constexpr Legend kMeterVuLeft{"VU", {204.6f, 49.0f, 212.6f, 51.7f}};
constexpr Legend kMeterVuRight{"VU", {271.0f, 49.0f, 278.4f, 51.7f}};
constexpr float kNeedleTipR = kMeterArcR + 1.6f;
constexpr Pt kMeterHole{240.4f, 101.0f};
constexpr float kMeterHoleD = 3.4f;
// the bezel's sloped sides, from the outer edge to the window
constexpr float kBezelBevel = 9.6f;

// The two big knobs: black domed knobs with a knurled rim and a white pointer line, over printed 0-100
// scales. The knob's edge measured all round (31.1 mm across); the knurl's band, the pointer's line
// and the ticks' outer ends from enlargements of the photo.
struct BigKnob {
	Pt c;
};
constexpr BigKnob kGain{{138.7f, 78.3f}};
constexpr BigKnob kPeak{{341.7f, 78.3f}};
constexpr float kKnobD = 31.1f, kKnurlR0 = 13.8f, kKnurlCount = 72;
constexpr float kPointerR0 = 2.2f, kPointerW = 0.8f;
constexpr float kScaleMinDeg = -141.0f, kScaleMaxDeg = 140.0f; // 0 and 100
constexpr float kScaleNumberR = 21.5f, kScaleNumberCap = 4.2f, kScaleTickR0 = 15.0f, kScaleTickR1 = 17.7f;

// The meter selector (three positions) and the power toggle.
constexpr Pt kSelector{407.6f, 46.0f};
constexpr float kSelectorD = 19.9f;
constexpr float kSelectorDeg[3] = {-45.0f, 0.0f, 45.0f}; // OUTPUT +10, GAIN REDUCTION, OUTPUT +4
constexpr Pt kPower{406.9f, 91.6f};
constexpr float kPowerBushingD = 8.6f;
// The meter zero: a screwdriver pot at the left end.
constexpr Pt kZero{75.5f, 91.0f};
constexpr float kZeroD = 8.0f;

// ====================================================================== the rear
// The rear of serial 286 (photos/reverb-99255188-sn286-grayface-rear.jpg, 1500 x 1000, straight on).
// The chassis' back plate spans px 90-1410 x 340-730; taken as wide as the hinged front (430.9 mm,
// the usual 17 in), so 3.063 px/mm (the panel's ears, 197 mm further off, give 2.906: the plate is
// nearer the lens), and centred on the 3U panel. Parts that stand out from the plate (the cans, the
// transformer) look lower in the photo than they sit, as the camera is above: the HA-100X can and the
// transformer's core are drawn ending inside the plate's bottom edge, as an oblique photo shows them.
// R37, below R3, and its FLAT arrow are hidden by cables on #286: from serial 1560's straight rear (R3
// to R37: 4.9 mm right, 29.1 down) and serial 425's print. The COMP / LIM switch of later units, in
// J1's place (the octal jumper socket; the drawing's J1 is a straight-through jumper), its legends as
// on #1560. docs/panel.md, "The rear".
constexpr Rect kRearPlate{25.9f, 3.0f, 456.8f, 130.3f};
constexpr Pt kRearScrews[14] = {{52.0f, 10.8f},  {32.7f, 29.4f},  {147.3f, 10.8f}, {35.3f, 104.8f}, {339.2f, 11.2f},
                                {452.5f, 29.8f}, {449.2f, 105.2f}, {76.4f, 39.6f},  {123.8f, 40.5f}, {324.5f, 47.1f},
                                {132.8f, 25.0f}, {199.7f, 25.0f},  {292.7f, 25.0f}, {360.5f, 25.4f}};
constexpr float kRearScrewD = 4.6f;
// the fuse holder's knurled cap
constexpr Pt kFuse{50.7f, 36.3f};
constexpr float kFuseD = 18.6f;
// the filter can (C7), end on, held by a clamp screwed either side
constexpr Pt kCan{100.0f, 41.5f};
constexpr float kCanD = 37.5f;
// the power transformer, end on (px from #286, 2x enlargement): its mounting frame on the plate with a
// screw in each top ear, the two end bells over the windings, the clamp straps either side of the
// core's laminations (the straps and core run to the plate's bottom edge; in the photo they stand out
// past it, being nearer the lens)
constexpr Rect kXfmrFrame{70.5f, 65.0f, 139.6f, 129.3f};
constexpr Rect kXfmrBellL{62.3f, 78.6f, 79.2f, 124.9f}, kXfmrBellR{114.0f, 76.5f, 139.6f, 123.8f};
constexpr Rect kXfmrStrapL{78.6f, 74.8f, 85.7f, 129.3f}, kXfmrStrapR{107.5f, 65.6f, 114.6f, 128.1f};
constexpr Rect kXfmrCore{85.2f, 78.1f, 108.0f, 129.3f};
constexpr Pt kXfmrScrews[2] = {{78.1f, 72.1f}, {127.6f, 71.8f}};
constexpr float kXfmrScrewD = 5.4f, kXfmrBellRadius = 5.0f;
// the mains cord's grommet; the cord drops from it
constexpr Pt kGrommet{53.6f, 101.6f};
constexpr float kGrommetD = 13.1f, kCordD = 6.0f;
// the type plate: red, its white bands, TYPE and SER. with their stamped fields
constexpr Rect kTypePlate{127.7f, 16.1f, 204.4f, 35.6f};
constexpr float kTypeBand[4] = {18.5f, 21.8f, 28.3f, 33.2f}; // white band, the row, white band
constexpr Rect kTypeInk{136.0f, 23.4f, 145.8f, 26.7f}, kTypeField{146.6f, 22.9f, 166.9f, 27.2f};
// the model stamped in the TYPE field (artwork place rear_model)
constexpr Rect kPlaceRearModel{150.6f, 23.4f, 161.6f, 26.7f};
constexpr Rect kSerInk{167.9f, 23.4f, 175.2f, 26.7f}, kSerField{176.8f, 22.9f, 197.2f, 27.2f};
// the maker's plate, its white face (px 895-1130 x 374-442), and its print's measured ink (artwork place
// rear_maker, between the end screws)
constexpr Rect kMakerPlate{288.6f, 14.2f, 365.3f, 36.3f};
constexpr Rect kPlaceRearMaker{296.27f, 14.78f, 357.29f, 35.57f};
// the terminal strips: TB2 (10-6, the output, 6 the stereo link) and TB1 (5-1, the input); each with
// a mounting screw at either end. Spade lugs on the wired terminals: TB2 10, 8 and 7, TB1 5, 3 and 1
// (as #286's), their wires up out of the view; TB2-6's when STEREO PARALLEL joins it to the other unit.
constexpr Rect kTb2{206.5f, 16.9f, 283.2f, 35.6f};
constexpr Rect kTb1{371.1f, 17.7f, 447.3f, 34.0f};
constexpr float kTbY = 25.9f;
constexpr float kTb2X[7] = {210.9f, 222.4f, 233.8f, 244.6f, 256.0f, 266.4f, 277.9f}; // end, 10, 9, 8, 7, 6, end
constexpr float kTb1X[7] = {375.8f, 386.6f, 398.0f, 409.4f, 420.8f, 431.9f, 442.7f}; // end, 5, 4, 3, 2, 1, end
constexpr float kTermD = 6.5f, kTbEndD = 4.6f;
constexpr float kLugTop = 7.9f, kLugBottom = 17.7f, kLugW = 4.6f, kWireW = 2.0f;
constexpr Legend kRearLegends[18] = {
	{"1/4  AMP  SB", {42.5f, 21.6f, 72.2f, 26.5f}}, {"10", {220.6f, 36.5f, 226.6f, 42.2f}}, {"9", {232.3f, 36.5f, 236.4f, 42.2f}},
	{"8", {242.1f, 36.5f, 246.2f, 42.2f}},          {"7", {254.0f, 36.5f, 257.6f, 42.2f}},  {"6", {264.2f, 36.5f, 267.7f, 42.2f}},
	{"5", {384.9f, 34.8f, 389.0f, 39.7f}},          {"4", {395.5f, 34.8f, 399.6f, 39.7f}},  {"3", {407.5f, 34.8f, 411.0f, 39.7f}},
	{"2", {418.4f, 34.8f, 422.5f, 39.7f}},          {"1", {431.0f, 34.8f, 433.6f, 39.7f}},  {"6AQ5", {187.4f, 41.2f, 203.8f, 45.4f}},
	{"12AX7", {185.8f, 75.5f, 204.4f, 80.4f}},      {"12BH7", {256.3f, 90.5f, 274.9f, 95.4f}}, {"R3", {225.0f, 53.6f, 233.1f, 58.5f}},
	{"T4A", {324.5f, 51.0f, 332.7f, 55.9f}},        {"R37", {227.1f, 103.6f, 239.1f, 108.5f}}, {"FLAT", {219.8f, 78.6f, 234.0f, 83.5f}}};
// FLAT's arrow, after the word: clockwise is flat
constexpr float kFlatArrowX0 = 235.6f, kFlatArrowX1 = 243.0f, kFlatArrowY = 81.05f;
// the tubes, end on through the plate: the shield's ring, the dark glass, the socket's flange (12BH7's
// flange hidden on #286: as 12AX7's)
struct Tube {
	Pt c;
	float ring, flange;
};
constexpr Tube kTubes[3] = {{{194.0f, 65.0f}, 22.9f, 27.7f}, {{194.6f, 99.3f}, 26.1f, 34.3f}, {{298.4f, 99.3f}, 29.4f, 34.3f}};
// the transformer cans, end on: UTC's two (the A-24 and the HA-100X; their makers' marks left off) and
// T4A, the cell, with its print
constexpr Rect kUtcUpper{279.5f, 38.9f, 319.0f, 81.3f};
constexpr Rect kUtcLower{384.9f, 77.7f, 445.3f, 129.3f};
// the UTC cans' embossed mark (artwork place utc, one file for both): a circle on each can's face, at
// the fraction of the face the photo shows it (upper: centre 0.47 across and 0.58 down, 0.60 of the
// width across; lower: 0.51, 0.43, 0.55)
constexpr Rect kPlaceUtcUpper{286.2f, 51.6f, 309.9f, 75.3f};
constexpr Rect kPlaceUtcLower{398.9f, 83.3f, 432.1f, 116.5f};
constexpr Rect kT4aCan{344.8f, 47.7f, 380.0f, 84.6f};
constexpr Legend kT4aCanInk{"T4A", {356.2f, 55.2f, 368.6f, 60.1f}};
// the screwdriver pots: a hex nut, the bush, the slotted shaft; R3 STEREO ADJ. and R37 LIM. RESP. ADJ.
constexpr Pt kR3{228.2f, 66.0f}, kR37{233.1f, 95.1f};
constexpr float kPotNutD = 14.0f, kPotBushD = 9.0f, kPotShaftD = 6.0f, kPotTurnDeg = 135.0f;
// the COMP / LIM toggle: up is COMP
constexpr Pt kModeSwitch{404.5f, 58.5f};
constexpr float kModeNutD = 13.0f, kModeBatLen = 7.0f;
constexpr Legend kModeLegends[2] = {{"COMP", {383.5f, 48.8f, 396.4f, 52.0f}}, {"LIM", {387.7f, 64.0f, 394.8f, 67.2f}}};

// The rear's colours, sampled from #286's rear and brought to the front's exposure (its panel grey
// reads 1.2 times darker there than the front photo's): the plate's aluminium at its top, the cover's
// edge, the ears' grey, and each part's own.
constexpr unsigned kRearPlateGrey = 0xffcbcfd6, kRearCover = 0xffdedcd6, kRearEar = 0xffb6b3ad, kStripBrown = 0xff3b1d14,
                   kTypeRed = 0xff9e2a2e, kMakerPlateWhite = 0xffdcdcd6, kUtcGrey = 0xffb9b9ad, kT4aSilver = 0xffbab9b4,
                   kBellGrey = 0xffadb2c0, kXfmrFrameGrey = 0xff838998, kStrapGrey = 0xffb4bac6, kCoreBlack = 0xff1c1d1d,
                   kLugPink = 0xffc8868f, kTubeRing = 0xffccc8c6, kTubeGlass = 0xff19120e, kCanGrey = 0xffcac9ce;

// Colours, sampled from the photo.
constexpr unsigned kPanelGrey = 0xffc5c6c8;
constexpr unsigned kInk = 0xff2a2a2c;
// The meter's face and bezel from serial 425's (unmodified: #286's bezel is a replacement), sampled
// where that photo's panel reads the same grey as #286's: the paper at its upper middle, the bezel's
// sloped sides each.
constexpr unsigned kMeterCream = 0xffe7cfa4;
constexpr unsigned kBezelTop = 0xff68727b, kBezelRight = 0xff717580, kBezelBottom = 0xff6f727b, kBezelLeft = 0xff545b63;
constexpr unsigned kMeterRed = 0xffc8322a;
constexpr unsigned kKnobBlack = 0xff121214;

} // namespace la2apanel
