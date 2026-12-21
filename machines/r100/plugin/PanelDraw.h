// What the front, REAR and SERVICE share to draw with: docs/panel.json and docs/board.json (built
// in), the panel's print, the case's speckled paint.
#pragma once

#include "Fonts.h"
#include "R100Panel.h"
#include "host/PanelFrame.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>

namespace r100::draw {

inline const lemus::panel::Mono &barMono()
{
	static const lemus::panel::Mono m = [](float size, int weight) { return fonts::mono(size, weight); };
	return m;
}

inline const juce::var &panel()
{
	static const juce::var v = juce::JSON::parse(juce::String::fromUTF8(R100Panel::panel_json, R100Panel::panel_jsonSize));
	return v;
}

inline float num(const juce::var &v, float fallback = 0) { return v.isVoid() ? fallback : float(double(v)); }
inline juce::Point<float> pointOf(const juce::var &v) { return {num(v[0]), num(v[1])}; }
inline juce::Rectangle<float> boxOf(const juce::var &v) { return {num(v[0]), num(v[1]), num(v[2]), num(v[3])}; }
inline juce::Colour hex(const juce::String &s) { return juce::Colour::fromString("ff" + s.fromFirstOccurrenceOf("#", false, false)); }
inline const juce::Array<juce::var> &listOf(const juce::var &v)
{
	static const juce::Array<juce::var> none;
	return v.isArray() ? *v.getArray() : none;
}

// Helvetica's cap height is 0.714 of the font's.
enum class Weight { Medium, Bold };
inline juce::Font printFont(float cap, Weight w)
{
	return juce::Font(juce::FontOptions("Helvetica Neue", w == Weight::Bold ? "Bold" : "Medium", cap / 0.714f));
}

// A line of print: its caps `cap` high with their foot at y, from x (align 0) or about it (1), drawn
// to `width` as measured (0: the typeface's own), within what the typeface allows.
inline void print(juce::Graphics &g, const juce::String &text, float x, float foot, float cap, float width, juce::Colour c, Weight weight = Weight::Bold,
                  int align = 1)
{
	if (text.isEmpty())
		return;
	// laid out large and scaled down: small sizes round their advances
	constexpr float kLay = 20;
	juce::GlyphArrangement ga;
	ga.addLineOfText(printFont(cap * kLay, weight), text, 0, 0);
	juce::Path p;
	ga.createPath(p);
	const auto b = p.getBounds();
	const float natural = b.getWidth() / kLay;
	const float sx = width > 0 && natural > 0 ? juce::jlimit(0.85f, text.length() == 1 ? 1.3f : 1.2f, width / natural) : 1.0f;
	const float w = natural * sx, left = align == 0 ? x : x - w / 2;
	g.setColour(c);
	g.fillPath(p, juce::AffineTransform::translation(-b.getX(), 0).scaled(sx / kLay, 1 / kLay).translated(left, foot));
}

// The case's paint: charcoal with a fine light and dark speckle (drawn in mm).
// The grain outlives every editor, so it's a software image: a native one on Windows is a Direct2D
// image holding JUCE's DirectX device, which then lived until the DLL's static destructors and was
// released there, under the loader lock: deleting the track or closing the project froze the host.
inline void paintSpeckle(juce::Graphics &g, const juce::Path &area, juce::Colour base)
{
	static const juce::Image grain = [] {
		juce::Image img(juce::Image::ARGB, 256, 256, true, juce::SoftwareImageType());
		juce::Image::BitmapData d(img, juce::Image::BitmapData::writeOnly);
		uint32_t s = 100u; // xorshift
		for (int y = 0; y < 256; ++y)
			for (int x = 0; x < 256; ++x) {
				s ^= s << 13;
				s ^= s >> 17;
				s ^= s << 5;
				const int v = int((s >> 11) & 255);
				d.setPixelColour(x, y, v > 168 ? juce::Colour(0xffb4bac8).withAlpha(float(v - 168) / 87.0f * 0.15f)
				                               : juce::Colour(0xff000000).withAlpha(float(168 - v) / 168.0f * 0.13f));
			}
		return img;
	}();
	g.setColour(base);
	g.fillPath(area);
	const juce::Graphics::ScopedSaveState keep(g);
	g.setFillType(juce::FillType(grain, juce::AffineTransform::scale(0.27f)));
	g.fillPath(area);
}

// A static layer (the front without its moving parts, the rear, the board), drawn once for the size
// on screen and put down 1:1 after that.
struct Still {
	juce::Image image;
	float scale = 0;
	template <class Draw> void paint(juce::Graphics &g, juce::Rectangle<int> area, Draw &&draw)
	{
		const float s = g.getInternalContext().getPhysicalPixelScaleFactor();
		if (image.isNull() || std::abs(s - scale) > 1e-4f) {
			scale = s;
			image = juce::Image(juce::Image::RGB, juce::jmax(1, int(std::ceil(float(area.getWidth()) * s))), juce::jmax(1, int(std::ceil(float(area.getHeight()) * s))), true);
			juce::Graphics ig(image);
			ig.addTransform(juce::AffineTransform::scale(s));
			draw(ig);
		}
		g.setOpacity(1.0f);
		g.drawImageTransformed(image, juce::AffineTransform::scale(1.0f / s).translated(area.getPosition().toFloat()));
	}
	void clear() { image = {}; }
};

} // namespace r100::draw
