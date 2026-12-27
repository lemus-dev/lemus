#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <initializer_list>

// What Kai Tracid's TB-303 looks like where it differs from any other, drawn while it is the unit on
// the bench (SERVICE, UNIT): blue LEDs, the "tracid" sticker over the TB-303 mark, and no cap on
// TUNING, so its pot's shaft shows in the well. Measured from a photo of the panel, straightened to
// panel millimetres.
namespace tb303::tracid {

// The LEDs: off as in the photo (turquoise lenses, its light balanced to the case's silver), lit the deep
// blue of a 465-470 nm LED. kLedCore is the lit dome's brightest spot.
constexpr juce::uint32 kLedUnlit = 0xff255567, kLedLit = 0xff0030ff, kLedGlow = 0xff0c38ff, kLedShine = 0xff9ecddb, kLedCore = 0xff5c80ff;

// The sticker went on slightly askew: up to the right, against the rule under TB-303 and the seam.
constexpr float kStickerTilt = 0.7f, kStickerDrop = 0.2f; // degrees; mm, which keeps the photo's gap to the seam

constexpr float kShaftRadius = 2.3f, kShaftSlot = 0.85f; // TUNING's bare shaft, mm

inline void addOutline(juce::Path &p, std::initializer_list<juce::Point<float>> points, float corner)
{
	juce::Path o;
	o.startNewSubPath(*points.begin());
	for (const auto *q = points.begin() + 1; q != points.end(); ++q)
		o.lineTo(*q);
	o.closeSubPath();
	p.addPath(o.createPathWithRoundedCorners(corner));
}

// The sticker's letters, in panel millimetres, as the photo has them but for the slope (their uprights
// lean with it already).
inline juce::Path letters()
{
	juce::Path p;
	p.setUsingNonZeroWinding(false); // the bowls of a and d are holes
	constexpr float r = 0.45f;
	addOutline(p, {{180.65f, 29.40f}, {182.10f, 29.40f}, {182.30f, 32.20f}, {184.72f, 32.20f}, {184.72f, 34.70f}, {182.28f, 34.70f}, {182.28f, 40.35f},
	               {183.92f, 40.35f}, {183.92f, 41.50f}, {180.82f, 41.50f}, {180.65f, 33.70f}, {179.58f, 33.50f}, {179.58f, 32.20f}, {180.65f, 32.20f}}, r);
	addOutline(p, {{186.65f, 32.22f}, {193.63f, 32.22f}, {193.63f, 34.82f}, {192.10f, 34.82f}, {192.05f, 33.38f}, {188.20f, 33.38f}, {188.18f, 35.32f},
	               {189.20f, 37.65f}, {189.20f, 41.50f}, {186.78f, 41.50f}}, r);
	addOutline(p, {{194.95f, 32.22f}, {203.25f, 32.22f}, {203.35f, 40.15f}, {204.55f, 40.30f}, {204.55f, 41.46f}, {195.02f, 41.50f}, {195.00f, 35.35f},
	               {201.85f, 35.25f}, {201.85f, 33.52f}, {194.95f, 33.52f}}, r);
	addOutline(p, {{197.64f, 36.72f}, {201.86f, 36.68f}, {201.90f, 40.08f}, {197.70f, 40.08f}}, r);
	addOutline(p, {{205.42f, 32.20f}, {214.20f, 32.14f}, {214.20f, 34.74f}, {211.10f, 34.74f}, {210.95f, 33.52f}, {207.15f, 33.62f}, {207.15f, 40.12f},
	               {212.68f, 40.12f}, {212.74f, 38.86f}, {214.32f, 38.86f}, {214.28f, 41.50f}, {205.48f, 41.50f}}, r);
	addOutline(p, {{215.98f, 32.14f}, {217.40f, 32.14f}, {217.60f, 35.25f}, {218.78f, 37.50f}, {218.80f, 41.50f}, {216.12f, 41.50f}}, r);
	p.addEllipse(215.75f, 28.73f, 1.86f, 1.86f);
	addOutline(p, {{227.74f, 27.99f}, {229.25f, 27.99f}, {229.42f, 41.50f}, {220.55f, 41.46f}, {220.48f, 32.18f}, {227.62f, 32.20f}}, r);
	addOutline(p, {{223.45f, 33.58f}, {227.68f, 33.54f}, {227.80f, 40.08f}, {223.48f, 40.14f}}, r);
	return p;
}

// The clear film they are printed on, cut close around them.
inline juce::Path film()
{
	juce::Path p;
	addOutline(p, {{179.05f, 28.60f}, {183.05f, 28.60f}, {183.40f, 30.60f}, {185.00f, 30.95f}, {213.60f, 30.95f}, {214.75f, 30.20f}, {215.00f, 28.00f},
	               {218.30f, 28.00f}, {218.75f, 30.20f}, {219.80f, 30.95f}, {226.20f, 30.95f}, {226.85f, 30.20f}, {227.00f, 27.86f}, {229.95f, 27.86f},
	               {230.10f, 41.10f}, {229.10f, 42.05f}, {179.70f, 42.05f}, {179.05f, 41.40f}}, 0.9f);
	return p;
}

inline void drawSticker(juce::Graphics &g)
{
	const auto askew = juce::AffineTransform::translation(-204.5f, 0.0f)
	                       .sheared(0.0f, -std::tan(juce::degreesToRadians(kStickerTilt)))
	                       .translated(204.5f, kStickerDrop);
	auto f = film(), ink = letters();
	f.applyTransform(askew);
	ink.applyTransform(askew);
	g.setColour(juce::Colours::white.withAlpha(0.26f));
	g.fillPath(f);
	g.setColour(juce::Colour(0xff6f6a5e).withAlpha(0.45f));
	g.strokePath(f, juce::PathStrokeType(0.1f));
	g.setColour(juce::Colour(0xff161618));
	g.fillPath(ink);
}

// TUNING without its cap: the pot's slotted shaft down in the well, turned to `angle` (radians, 0 up).
// It still turns.
inline void drawShaft(juce::Graphics &g, juce::Point<float> c, float angle, bool hover)
{
	const float r = kShaftRadius;
	g.setColour(juce::Colours::black.withAlpha(0.45f));
	g.fillEllipse(c.x - r + 0.35f, c.y - r + 0.6f, 2 * r, 2 * r);
	juce::ColourGradient end(juce::Colour(hover ? 0xff8b8d90 : 0xff66686b), c.x - r * 0.6f, c.y - r * 0.7f, juce::Colour(hover ? 0xff4c4e51 : 0xff303235), c.x + r * 0.8f,
	                         c.y + r * 0.9f, true);
	g.setGradientFill(end);
	g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
	g.setColour(juce::Colours::white.withAlpha(0.28f));
	g.drawEllipse(c.x - r + 0.06f, c.y - r + 0.06f, 2 * r - 0.12f, 2 * r - 0.12f, 0.12f);
	// The slot across it, open at the end that points: the way the cap's notch faced.
	const auto turn = juce::AffineTransform::rotation(angle).translated(c.x, c.y);
	juce::Path slot, mouth;
	slot.addRectangle(-kShaftSlot * 0.5f, -r * 0.97f, kShaftSlot, 2 * r * 0.94f);
	mouth.addRectangle(-kShaftSlot * 0.62f, -r * 0.97f, kShaftSlot * 1.24f, 0.95f);
	slot.applyTransform(turn);
	mouth.applyTransform(turn);
	g.setColour(juce::Colour(0xff1c1d1f));
	g.fillPath(slot);
	g.setColour(juce::Colour(0xff050506));
	g.fillPath(mouth);
}

} // namespace tb303::tracid
