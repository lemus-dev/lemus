// Artwork: the brand marks a machine's panel draws, from the user's ROM folder. Lemus ships no
// marks: without artwork, panels draw none. Two kinds (host/Roms.h finds both):
//
// - A place's own file (machines that list places, ArtworkSpec::places): one SVG or PNG per place
//   on the panel, in artwork/<machine>/ in the ROM folder (or artwork/<machine>.zip), as MAME keeps
//   artwork, drawn as it looks, scaled to fit the place's box with its proportions kept and
//   centred in it. Only what it draws counts: a page's margins and a PNG's transparent border
//   don't. Transparent parts show the panel. The Artwork pop-up on the bar lists the places.
// - An artwork pack, the older kind: one SVG (<machine>.svg, loose or in <machine>.zip). Each mark
//   is the element whose id is the mark's name (a path, a shape, text, or a group of them, with any
//   transforms and curves), in the SVG's own units, which are the panel's millimetres; the page
//   size and viewBox are ignored. Only the outline is used: colours come from the panel. It still
//   fills the places that have no file of their own. A machine can give a blank pack, its mark
//   slots commented out, which the host writes into the ROM folder for the user to fill in if the
//   machine has no places; a pack with no marks counts as none.
#pragma once

#include "Roms.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <cstring>
#include <functional>
#include <memory>
#include <vector>

namespace lemus {

// An SVG from its XML. JUCE's reader (lunasvg) does its own parsing, and reads less than files in the
// wild hold: none of a DOCTYPE's entities (Illustrator), no prefix on the SVG tags (svg:path), and
// nothing in a <switch> (Illustrator again). juce::XmlDocument has put the entities in; the other two
// are changed here. Images it links to aren't read.
inline std::unique_ptr<juce::DrawableComposite> drawableFromSvg(juce::XmlElement svg)
{
	const auto prefix = svg.getTagName().dropLastCharacters(svg.getTagNameWithoutNamespace().length()); // "svg:", or nothing
	const std::function<void(juce::XmlElement &)> plain = [&](juce::XmlElement &e) {
		if (e.isTextElement())
			return;
		if (prefix.isNotEmpty() && e.getTagName().startsWith(prefix))
			e.setTagName(e.getTagNameWithoutNamespace());
		if (e.hasTagName("switch"))
			e.setTagName("g");
		for (auto *child : e.getChildIterator())
			plain(*child);
	};
	plain(svg);
	// One line: line breaks put between a text's parts would show as spaces.
	return juce::Drawable::createFromSVGString(svg.toString(juce::XmlElement::TextFormat().singleLine().withoutHeader()));
}

// A place's file: an SVG or a PNG, drawn as it looks.
class Picture {
public:
	static constexpr int kMaxSide = 8192; // pixels, for a PNG

	// Told apart by their content, whatever the file is called. Null if it's neither, Lemus can't
	// read it, a PNG is over kMaxSide pixels a side, or it draws nothing.
	static std::shared_ptr<const Picture> load(const juce::MemoryBlock &data)
	{
		auto p = std::make_shared<Picture>();
		static const char png[] = "\x89PNG\r\n\x1a\n";
		if (data.getSize() > 24 && std::memcmp(data.getData(), png, 8) == 0) {
			// Its size first, from the header: a small file can be a huge image.
			const auto *b = static_cast<const uint8_t *>(data.getData());
			const auto be = [b](int at) { return (uint32_t(b[at]) << 24) | (uint32_t(b[at + 1]) << 16) | (uint32_t(b[at + 2]) << 8) | uint32_t(b[at + 3]); };
			if (be(16) == 0 || be(20) == 0 || be(16) > uint32_t(kMaxSide) || be(20) > uint32_t(kMaxSide))
				return nullptr;
			juce::MemoryInputStream in(data, false);
			auto image = juce::PNGImageFormat().decodeImage(in);
			if (!image.isValid())
				return nullptr;
			image = image.convertedToFormat(juce::Image::ARGB);
			const auto drawn = visiblePixels(image);
			if (drawn.isEmpty())
				return nullptr;
			image = image.getClippedImage(drawn).createCopy();
			p->m_content = image.getBounds().toFloat();
			// Halved down to small sizes, so a large PNG drawn small stays smooth.
			p->m_levels.push_back(image);
			while (image.getWidth() >= 32 && image.getHeight() >= 8) {
				image = image.rescaled(image.getWidth() / 2, image.getHeight() / 2, juce::Graphics::highResamplingQuality);
				p->m_levels.push_back(image);
			}
			return p;
		}
		const auto xml = juce::XmlDocument::parse(data.toString());
		if (xml == nullptr || !xml->hasTagNameIgnoringNamespace("svg"))
			return nullptr;
		// In the drawing's own units (its viewBox's), whatever size the page is given: JUCE scales a page
		// in millimetres to pixels.
		auto box = juce::StringArray::fromTokens(xml->getStringAttribute("viewBox"), " ,\t\r\n", {});
		box.removeEmptyStrings();
		if (box.size() == 4 && box[2].getDoubleValue() > 0 && box[3].getDoubleValue() > 0) {
			xml->setAttribute("width", box[2]);
			xml->setAttribute("height", box[3]);
		}
		p->m_svg = drawableFromSvg(*xml);
		if (p->m_svg == nullptr)
			return nullptr;
		// What it draws, found by drawing it: an editor's page frame, an empty layer or a clip path
		// have bounds but draw nothing. Coarse over all it has, then fine over what showed.
		const auto all = p->m_svg->getDrawableBounds();
		if (all.isEmpty())
			return nullptr;
		const auto coarse = visibleArea(*p->m_svg, all.expanded(all.getWidth() * 0.05f, all.getHeight() * 0.05f), 1024);
		if (coarse.isEmpty())
			return nullptr;
		const float margin = juce::jmax(all.getWidth(), all.getHeight()) * 1.1f / 1024.0f * 2.0f;
		p->m_content = visibleArea(*p->m_svg, coarse.expanded(margin), 2048);
		return p->m_content.isEmpty() ? nullptr : p;
	}

	bool isSvg() const { return m_svg != nullptr; }
	// What it draws, in its own units (an SVG's, a PNG's pixels after the transparent border).
	juce::Rectangle<float> content() const { return m_content; }

	// Draws it as it looks, scaled to fit `box` with its proportions kept, and centred in it.
	void drawWithin(juce::Graphics &g, juce::Rectangle<float> box) const
	{
		if (m_content.isEmpty() || box.isEmpty())
			return;
		const auto fit = juce::RectanglePlacement(juce::RectanglePlacement::centred).getTransformToFit(m_content, box);
		if (m_svg != nullptr) {
			m_svg->draw(g, 1.0f, fit);
			return;
		}
		// The smallest level still at least as wide as the pixels it covers.
		const float wide = m_content.getWidth() * std::abs(fit.mat00) * g.getInternalContext().getPhysicalPixelScaleFactor(); // fit only scales and moves
		size_t k = 0;
		while (k + 1 < m_levels.size() && float(m_levels[k + 1].getWidth()) >= wide)
			++k;
		const auto &image = m_levels[k];
		juce::Graphics::ScopedSaveState s(g);
		g.setOpacity(1.0f); // an image takes the current colour's opacity: a panel's last translucent fill
		g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
		g.drawImageTransformed(image,
		                       juce::AffineTransform::scale(m_content.getWidth() / float(image.getWidth()), m_content.getHeight() / float(image.getHeight()))
		                           .followedBy(fit));
	}

private:
	// The pixels with any opacity.
	static juce::Rectangle<int> visiblePixels(const juce::Image &image)
	{
		const juce::Image::BitmapData bd(image, juce::Image::BitmapData::readOnly);
		int x0 = bd.width, y0 = bd.height, x1 = -1, y1 = -1;
		for (int y = 0; y < bd.height; ++y)
			for (int x = 0; x < bd.width; ++x)
				if (bd.getPixelColour(x, y).getAlpha() > 0) {
					x0 = std::min(x0, x);
					x1 = std::max(x1, x);
					y0 = std::min(y0, y);
					y1 = std::max(y1, y);
				}
		return x1 < 0 ? juce::Rectangle<int>() : juce::Rectangle<int>(x0, y0, x1 + 1 - x0, y1 + 1 - y0);
	}

	// Where in `area` (the drawable's units) it draws, drawn `px` pixels on the long side.
	static juce::Rectangle<float> visibleArea(const juce::Drawable &d, juce::Rectangle<float> area, int px)
	{
		const float scale = float(px) / juce::jmax(area.getWidth(), area.getHeight());
		juce::Image image(juce::Image::ARGB, juce::jmax(1, int(std::ceil(area.getWidth() * scale))), juce::jmax(1, int(std::ceil(area.getHeight() * scale))), true,
		                  juce::SoftwareImageType());
		{
			juce::Graphics g(image);
			d.draw(g, 1.0f, juce::AffineTransform::translation(-area.getX(), -area.getY()).scaled(scale));
		}
		const auto r = visiblePixels(image).toFloat();
		return r.isEmpty() ? juce::Rectangle<float>() : (r / scale) + area.getPosition();
	}

	std::unique_ptr<juce::Drawable> m_svg;
	std::vector<juce::Image> m_levels; // a PNG without its transparent border, then halved
	juce::Rectangle<float> m_content;
};

struct Mark {
	juce::String id;
	juce::Path outline; // from a pack: panel millimetres, in the frame the panel uses for this mark
	std::shared_ptr<const Picture> picture; // from the place's own file, drawn as it looks
};

class Artwork {
public:
	Artwork() = default;

	// Reads a pack; an empty Artwork if `svg` is null or isn't an SVG.
	static Artwork parse(const juce::MemoryBlock *svg)
	{
		Artwork a;
		if (svg == nullptr || svg->isEmpty())
			return a;
		auto xml = juce::XmlDocument::parse(svg->toString());
		if (xml == nullptr || !xml->hasTagNameIgnoringNamespace("svg"))
			return a;
		// The SVG's own units are the panel's millimetres: without a viewBox, JUCE doesn't scale them.
		// A page size it does need: with none it takes the drawing's own, which is nothing for one left
		// of or above 0. What is outside the page still counts.
		xml->removeAttribute("viewBox");
		for (const char *attribute : {"width", "height"})
			xml->setAttribute(attribute, 100);
		show(*xml);
		fence(*xml);
		if (const auto root = drawableFromSvg(*xml)) {
			std::vector<size_t> open;
			collect(*root, {}, open, a.m_marks);
		}
		auto &m = a.m_marks;
		m.erase(std::remove_if(m.begin(), m.end(), [](const Mark &x) { return x.outline.isEmpty(); }), m.end());
		return a;
	}

	// A machine with places: its pack (if any), with each place that has a file of its own taking
	// that instead. `roms` holds them as host/Roms.h's addArtwork put them.
	static Artwork load(const RomSet &roms, const ArtworkSpec &spec)
	{
		auto a = parse(roms.find(spec.name));
		for (const auto &place : spec.places)
			if (const auto *data = roms.find(ArtworkSpec::key(place.id)))
				if (auto picture = Picture::load(*data)) {
					auto &m = a.m_marks;
					m.erase(std::remove_if(m.begin(), m.end(), [&](const Mark &x) { return x.id == place.mark; }), m.end());
					m.push_back({place.mark, {}, std::move(picture)});
				}
		return a;
	}

	const Mark *find(const juce::String &id) const
	{
		for (const auto &m : m_marks)
			if (m.id == id)
				return &m;
		return nullptr;
	}
	const std::vector<Mark> &marks() const { return m_marks; }
	bool empty() const { return m_marks.empty(); }

private:
	static constexpr const char *kFrom = "lemus-mark-from ", *kTo = "lemus-mark-to ";

	// Everything filled and nothing hidden: only the outlines count, and JUCE's reader leaves out what it wouldn't
	// paint (no fill and no stroke, a layer switched off in the editor). A stroked shape stays its stroke's outline.
	static void show(juce::XmlElement &parent)
	{
		for (auto *e : parent.getChildIterator()) {
			if (e->isTextElement() || e->hasTagNameIgnoringNamespace("clipPath") || e->hasTagNameIgnoringNamespace("mask"))
				continue;
			const auto own = e->getStringAttribute("style").trim();
			e->setAttribute("style", (own.isEmpty() ? juce::String() : own + ";") + "display:inline;visibility:visible;opacity:1;fill:#000;fill-opacity:1");
			show(*e);
		}
	}

	// Every element with an id is a mark, groups included (editors wrap everything in layers, so
	// their children are looked at too). JUCE's reader gives back the shapes alone, in order, with no
	// groups, so each mark's shapes are put between two of our own, named after it. What is only
	// drawn through a reference (defs and the like) is no mark.
	static void fence(juce::XmlElement &parent)
	{
		for (int i = 0; i < parent.getNumChildElements(); ++i) {
			auto &e = *parent.getChildElement(i);
			const auto tag = e.getTagNameWithoutNamespace();
			const bool group = tag == "g" || tag == "svg" || tag == "a" || tag == "switch";
			static const juce::StringArray shapes{"path", "rect", "circle", "ellipse", "line", "polyline", "polygon", "text", "image", "use"};
			if (e.isTextElement() || (!group && !shapes.contains(tag)))
				continue;
			if (group)
				fence(e);
			if (const auto id = e.getStringAttribute("id"); id.isNotEmpty()) {
				const auto post = [&](const char *which) {
					auto *p = new juce::XmlElement(e.getTagName().dropLastCharacters(tag.length()) + "path"); // with the file's prefix, if any
					p->setAttribute("id", which + id);
					p->setAttribute("d", "M0 0h1v1z");
					p->setAttribute("style", "fill:#000;fill-opacity:1;stroke:none;display:inline;visibility:visible;opacity:1");
					return p;
				};
				parent.insertChildElement(post(kFrom), i);
				parent.insertChildElement(post(kTo), i + 2);
				i += 2;
			}
		}
	}

	// The marks, from the shapes between their fences. A mark's outline is its shapes' together,
	// filled even-odd if any of them is.
	static void collect(const juce::DrawableComposite &parent, const juce::AffineTransform &above, std::vector<size_t> &open, std::vector<Mark> &out)
	{
		const auto transform = parent.getDrawableTransform().followedBy(above);
		for (int i = 0; i < parent.getNumChildren(); ++i) {
			const auto &d = parent.getChild(i);
			if (d.getName().startsWith(kFrom)) {
				open.push_back(out.size());
				out.push_back({d.getName().substring(int(std::strlen(kFrom))), {}, nullptr});
			} else if (d.getName().startsWith(kTo)) {
				if (!open.empty())
					open.pop_back();
			} else if (const auto *group = dynamic_cast<const juce::DrawableComposite *>(&d)) {
				collect(*group, transform, open, out);
			} else if (!open.empty()) {
				auto outline = d.getOutlineAsPath();
				outline.applyTransform(transform);
				for (const auto m : open) {
					auto &whole = out[m].outline;
					const bool evenOdd = !whole.isUsingNonZeroWinding() || !outline.isUsingNonZeroWinding();
					whole.addPath(outline);
					whole.setUsingNonZeroWinding(!evenOdd);
				}
			}
		}
	}

	std::vector<Mark> m_marks;
};

// A machine with places (its processor): when the artwork folder changes (Rescan, or the Artwork
// pop-up opening), the host hands it the new artwork (message thread), then builds its editor again.
class ArtworkUser {
public:
	virtual ~ArtworkUser() = default;
	virtual void setArtwork(Artwork artwork) = 0;
};

} // namespace lemus
