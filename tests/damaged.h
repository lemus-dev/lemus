// A saved unit with a few of its bytes changed, as in a damaged session: loaded or refused, every block after
// it comes back soon and every sample is a number. And a good one, which is never taken for a damaged one. For a
// machine's plugintest.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <random>
#include <vector>

namespace lemus::test {

// How many of `count` damaged ones left sound that isn't a number, or took over a second. `load` takes the
// bytes, `run` plays a moment and says whether every sample was one.
template <class Load, class Run>
int damagedStates(const std::vector<uint8_t> &good, int count, Load &&load, Run &&run, size_t edge = 2048)
{
	std::mt19937 rng(2);
	int bad = 0;
	for (int i = 0; i < count; ++i) {
		auto state = good;
		// half of them within `edge` bytes of either end: the memory, where any byte is as good as another, is
		// most of the rest
		size_t at = rng() % state.size();
		if (rng() & 1)
			at = rng() & 1 ? rng() % std::min(state.size(), edge) : state.size() - 1 - rng() % std::min(state.size(), edge);
		for (size_t end = std::min(state.size(), at + 1 + rng() % 4); at < end; ++at)
			state[at] = rng() & 1 ? 0xff : uint8_t(rng());
		const auto start = std::chrono::steady_clock::now();
		load(state);
		const bool numbers = run();
		bad += numbers && std::chrono::steady_clock::now() - start < std::chrono::seconds(1) ? 0 : 1;
	}
	return bad;
}

// Good ones: a unit played for `seconds` at each of a DAW's sample rates, saved (while it sounds, or quiet), and
// another loaded with it, which plays on as the first does. `make(rate)` gives a unit, `hit` plays notes on it,
// `next` gives its next n samples and `save` its bytes. Returns the rates at which the two differ.
template <class Make, class Hit, class Next, class Save>
juce::String goodStatesLost(double seconds, bool sounding, Make &&make, Hit &&hit, Next &&next, Save &&save)
{
	juce::StringArray lost;
	for (const double rate : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
		const auto a = make(rate), b = make(rate);
		hit(*a);
		next(*a, int(seconds * rate));
		if (sounding) {
			hit(*a);
			next(*a, int(0.05 * rate));
		}
		bool same = b->loadState(save(*a)) && next(*a, int(0.2 * rate)) == next(*b, int(0.2 * rate));
		hit(*a);
		hit(*b);
		same = same && next(*a, int(0.2 * rate)) == next(*b, int(0.2 * rate));
		if (!same)
			lost.add(juce::String(rate, 0));
	}
	return lost.joinIntoString(", ");
}

// Opened at 48 kHz, one saved at another of those rates plays its next notes as one saved at 48 kHz does: as long, and
// the same sound but for where its samples fall. Returns the rates at which it doesn't.
template <class Make, class Hit, class Next, class Save>
juce::String otherRatesLost(double seconds, Make &&make, Hit &&hit, Next &&next, Save &&save)
{
	constexpr int kLength = 24000, kShift = 480;
	const auto open = [&](double rate) {
		const auto a = make(rate), b = make(48000.0);
		hit(*a);
		next(*a, int(seconds * rate));
		if (!b->loadState(save(*a)))
			return std::vector<float>(size_t(kLength), 0.0f);
		next(*b, 4800);
		hit(*b);
		return next(*b, kLength);
	};
	const auto want = open(48000.0);
	juce::StringArray lost;
	for (const double rate : {44100.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
		const auto got = open(rate);
		double best = 0;
		for (int shift = -kShift; shift <= kShift; ++shift) {
			double ab = 0, aa = 1e-30, bb = 1e-30;
			for (int i = kShift; i < kLength - kShift; ++i) {
				const double x = want[size_t(i)], y = got[size_t(i + shift)];
				ab += x * y, aa += x * x, bb += y * y;
			}
			best = std::max(best, ab / std::sqrt(aa * bb));
		}
		if (best < 0.9)
			lost.add(juce::String(rate, 0) + ": " + juce::String(best, 2));
	}
	return lost.joinIntoString(", ");
}

// A resampler given the place of one at another rate, by `load`: its first 64 outputs take the inputs they should (with
// fewer the unit runs slow meanwhile), and a tone put in comes out where its position tells. Returns where not. To a rate
// up to the input's, `native`.
template <class Resampler, class Load> juce::String otherPlacesLost(double native, Load &&load)
{
	juce::StringArray lost;
	for (const double from : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0})
		for (const double to : {44100.0, 48000.0, 96000.0}) {
			Resampler a, b;
			a.prepare(native, from, 1);
			b.prepare(native, to, 1);
			float in = 0, out = 0;
			for (int k = 0; k < int(from); ++k)
				while (!a.push(&in, &out)) {
				}
			load(a, b);
			int inputs = 0;
			double worst = 0;
			const double w = juce::MathConstants<double>::twoPi * 1000 / native;
			for (int outs = 0; outs < 3000;) {
				const auto at = b.phase();
				in = float(std::sin(w * double(at.count)));
				inputs += outs < 64 ? 1 : 0;
				if (b.push(&in, &out) && ++outs > 1000)
					worst = std::max(worst, std::abs(out - std::sin(w * at.pos)));
			}
			if (inputs < 62 * native / to || worst > 0.01)
				lost.add(juce::String(from, 0) + " to " + juce::String(to, 0) + ": " + juce::String(inputs) + " inputs for " + juce::String(64 * native / to, 0) + ", off by " + juce::String(worst, 2));
		}
	return lost.joinIntoString("; ");
}

// The same through a plugin's session, whose `attribute` holds the unit.
template <class Run> int damagedSessions(juce::AudioProcessor &p, const char *attribute, int count, Run &&run, size_t edge = 2048)
{
	juce::MemoryBlock session;
	p.getStateInformation(session);
	const auto xml = juce::AudioProcessor::getXmlFromBinary(session.getData(), int(session.getSize()));
	juce::MemoryOutputStream was;
	if (xml == nullptr || !juce::Base64::convertFromBase64(was, xml->getStringAttribute(attribute)) || was.getDataSize() == 0)
		return count; // (no unit in it)
	const auto *b = static_cast<const uint8_t *>(was.getData());
	return damagedStates(
	    {b, b + was.getDataSize()}, count,
	    [&](const std::vector<uint8_t> &state) {
		    xml->setAttribute(attribute, juce::Base64::toBase64(state.data(), state.size()));
		    juce::MemoryBlock damaged;
		    juce::AudioProcessor::copyXmlToBinary(*xml, damaged);
		    p.setStateInformation(damaged.getData(), int(damaged.getSize()));
	    },
	    run, edge);
}

// A `session` without its unit or with one this build can't take, only its memory ("ram") left to load: where a save
// after that gives another memory. Before any audio has run; and in the block that loads it, asked for from the DAW's
// playhead, the running unit's own changed meanwhile (`poke`, twice: there and back).
template <class Poke> juce::String memoryLost(juce::AudioProcessor &p, const juce::MemoryBlock &session, bool hasUnit, Poke &&poke)
{
	struct Head : juce::AudioPlayHead {
		std::function<void()> asked;
		juce::Optional<PositionInfo> getPosition() const override
		{
			asked();
			return {};
		}
	} head;
	const auto treeOf = [](const juce::MemoryBlock &b) { return juce::ValueTree::fromXml(*juce::AudioProcessor::getXmlFromBinary(b.getData(), int(b.getSize()))); };
	auto tree = treeOf(session);
	const auto ram = *tree.getProperty("ram").getBinaryData();
	tree.removeProperty("unit", nullptr);
	if (hasUnit)
		tree.setProperty("unit", juce::var(juce::MemoryBlock(16)), nullptr);
	const auto kept = [&] {
		juce::MemoryBlock b;
		p.getStateInformation(b);
		const auto saved = treeOf(b);
		const auto *own = saved.getProperty("ram").getBinaryData();
		return own != nullptr && *own == ram;
	};
	juce::StringArray lost;
	juce::MemoryBlock b;
	juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), b);
	p.setStateInformation(b.getData(), int(b.getSize()));
	for (auto *q : p.getParameters()) // the playhead is asked with SYNC on
		if (const auto *id = dynamic_cast<juce::AudioProcessorParameterWithID *>(q); id != nullptr && id->paramID == "sync")
			q->setValueNotifyingHost(1.0f);
	if (!kept())
		lost.add("before any audio");
	bool during = false;
	head.asked = [&] {
		poke();
		during = kept();
		poke();
	};
	p.setPlayHead(&head);
	p.prepareToPlay(48000, 256);
	juce::AudioBuffer<float> audio(p.getTotalNumOutputChannels(), 256);
	juce::MidiBuffer midi;
	p.processBlock(audio, midi);
	p.setPlayHead(nullptr);
	if (!during)
		lost.add("in the first block");
	return lost.joinIntoString(", ");
}

} // namespace lemus::test
