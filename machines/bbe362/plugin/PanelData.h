// The 362's front panel in millimetres from the plate's top left corner, as docs/panel.md measures
// it (a frame of a video of a racked unit, 2.57 px/mm across the knob row, its keystone taken out;
// details from listing photos). About +-1 mm.
#pragma once

namespace bbe362panel {

struct Rect {
	float x0, y0, x1, y1;
	constexpr float w() const { return x1 - x0; }
	constexpr float h() const { return y1 - y0; }
	constexpr float cx() const { return 0.5f * (x0 + x1); }
	constexpr float cy() const { return 0.5f * (y0 + y1); }
};
struct Pt {
	float x, y;
};
struct Legend {
	const char *text;
	Rect ink; // the printed letters' ink box
};

constexpr float kWidth = 482.6f, kHeight = 43.66f;

// the rack ears' slots (EIA: 465.1 mm apart)
constexpr Pt kSlots[4] = {{8.75f, 5.96f}, {8.75f, 37.7f}, {473.85f, 5.96f}, {473.85f, 37.7f}};
constexpr float kSlotW = 12.4f, kSlotH = 7.2f;

// The end caps: horizontal bars of colour on the black plate, from each end inwards, thinning as they
// go and ending on a stair: the top six bars furthest in, the bottom seven least.
constexpr int kBars = 16;
constexpr float kBarTop = 1.0f, kBarPitch = 2.63f;
constexpr float kBarEnd[3] = {84.0f, 83.0f, 80.0f}; // from the end: bars 0-5, 6-8, 9-15
inline constexpr float barEnd(int i) { return i < 6 ? kBarEnd[0] : i < 9 ? kBarEnd[1] : kBarEnd[2]; }
// the bar's share of its pitch at a fraction u of the way in (1.40 - 1.29 u, kept within these)
constexpr float kBarDutyMax = 0.78f, kBarDutyMin = 0.10f;

// the screws: the caps' (Phillips) and the plate's own pair right of BBE PROCESS
constexpr Pt kCapScrews[4] = {{35.4f, 7.3f}, {35.4f, 37.3f}, {451.7f, 7.3f}, {451.7f, 37.3f}};
constexpr Pt kPlateScrews[2] = {{249.7f, 5.1f}, {249.7f, 38.9f}};
constexpr float kScrewD = 5.6f;

// the knobs: black, fluted, a white pointer; nine dots from MIN to MAX at +-120 degrees
constexpr Pt kLo = {145.8f, 24.0f}, kProcess = {197.8f, 24.0f};
constexpr float kKnobD = 12.5f, kDotR = 10.0f, kDotD = 0.9f, kSweepDeg = 120.0f;
constexpr int kDots = 9;

// the LEDs (3 mm): CLIP A and B, red; FUNCTION's, red and green
constexpr Pt kClipA = {113.3f, 25.8f}, kClipB = {230.2f, 25.8f}, kFunctionLed = {268.4f, 24.9f};
constexpr float kLedD = 3.0f;

// FUNCTION: a red square cap, pushed in for IN
constexpr Pt kFunction = {281.4f, 30.8f};
constexpr float kButton = 5.4f;

// POWER: a black rocker in its bezel, ON on the left
constexpr Rect kRockerBezel = {413.4f, 13.8f, 433.8f, 29.1f};
constexpr Rect kRocker = {418.1f, 17.3f, 430.8f, 28.5f};

// the rule under the knobs, from CLIP A's corner to FUNCTION, with ticks up at each control; the rule
// from BBE PROCESS across and down to OUT
constexpr float kRuleY = 35.3f, kTickTop = 34.1f, kCornerTop = 33.0f;
constexpr float kRuleX0 = 113.3f, kRuleX1 = 281.4f, kRuleW = 0.35f;
constexpr float kTicks[3] = {145.8f, 197.8f, 230.2f};
constexpr float kTopRuleY = 5.4f, kTopRuleX0 = 253.6f, kTopRuleX1 = 281.9f, kTopRuleDrop = 8.6f;

// FUNCTION's legend icons: the cap up (OUT) and down (IN), above it
constexpr Rect kIconOut = {277.9f, 18.0f, 283.9f, 21.2f};
constexpr Rect kIconIn = {277.7f, 25.7f, 283.9f, 26.7f};

constexpr Legend kLegends[] = {
	{"CLIP", {110.6f, 20.6f, 115.9f, 22.4f}},
	{"A", {112.6f, 30.4f, 114.0f, 32.1f}},
	{"CLIP", {227.5f, 20.6f, 232.8f, 22.4f}},
	{"B", {229.5f, 30.4f, 230.9f, 32.1f}},
	{"MIN", {135.2f, 32.1f, 140.4f, 34.0f}},
	{"MAX", {150.8f, 32.1f, 156.7f, 34.0f}},
	{"MIN", {187.4f, 32.1f, 192.7f, 34.0f}},
	{"MAX", {202.7f, 32.1f, 208.8f, 34.0f}},
	{"LO CONTOUR", {138.4f, 37.6f, 154.5f, 39.6f}},
	{"PROCESS", {192.4f, 37.6f, 204.1f, 39.6f}},
	{"FUNCTION", {274.8f, 37.6f, 287.7f, 39.6f}},
	{"OUT", {278.6f, 14.8f, 283.7f, 16.3f}},
	{"IN", {279.6f, 22.4f, 282.2f, 24.2f}},
	{"POWER", {418.4f, 11.0f, 427.6f, 12.7f}},
	{"ON", {413.7f, 32.1f, 417.6f, 34.0f}},
	{"OFF", {427.7f, 32.1f, 432.0f, 34.0f}},
};
// the arrows beside ON and OFF: points left (ON) and right (OFF)
constexpr Rect kArrowOn = {418.6f, 32.0f, 421.0f, 34.2f}, kArrowOff = {424.9f, 32.0f, 426.9f, 34.2f};

// the artwork places (the user's own files): the model legend on the left cap, BBE PROCESS, the logo
constexpr Rect kPlaceModel = {4.0f, 16.2f, 58.0f, 31.4f};
constexpr Rect kPlaceProcess = {208.9f, 4.6f, 245.0f, 7.6f};
constexpr Rect kPlaceMaker = {448.5f, 15.8f, 477.3f, 27.0f};

// colours: the plate's black anodising, the caps' blue, the print
constexpr unsigned kPlate = 0xff222224, kCap = 0xff24497e, kInk = 0xffe6e6e4;
constexpr unsigned kKnob = 0xff141416, kButtonRed = 0xffd8241e;
constexpr unsigned kLedRedOn = 0xffff3a2a, kLedRedOff = 0xff5a1410, kLedGreenOn = 0xff5cff5a, kLedOff = 0xff2a2a26;

} // namespace bbe362panel
