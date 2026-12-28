// Headless test of the Proteus/1 XR's processor: a new unit comes up initialized on 000 Stereo
// Piano, MIDI plays it at the level standard, the panel's keys and DATA knob work the firmware, a
// session keeps the battery RAM and the whole board, it sleeps (the hiss runs on) and wakes, the
// same session and MIDI give the same output, POWER with MASTER + EDIT held enters the
// diagnostics, the SUB jacks, VOLUME, and random MIDI leaves it finite and bounded. Needs the ROMs
// from the private folder.
//
//   proteusplugintest [--snapshot out.png [--scale S] [--clean] [--help]]
//   proteusplugintest --save-state PRESET FILE   a new unit on PRESET (0-383) as a Lemus session
//                  state (for A/B scenes)
#include "ArtworkPlaces.h"
#include "HardwareView.h"
#include "PluginProcessor.h"
#include "proteus/core/hd44780.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <random>

namespace {

int g_failures = 0;
void check(bool ok, const char *what)
{
	std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		++g_failures;
}

constexpr double kRate = 48000.0;
constexpr int kBlock = 480;
juce::MemoryBlock g_low, g_high, g_font, g_waves[8], g_expansion[8];

lemus::Artwork privateArtwork()
{
	const auto spec = proteus::artworkSpec();
	const juce::File dir(juce::String(LEMUS_PRIVATE_DIR) + "/proteus/artwork");
	lemus::RomSet files;
	for (const auto &place : spec.places)
	{
		juce::MemoryBlock b;
		if (dir.getChildFile(place.id + ".svg").loadFileAsData(b) || dir.getChildFile(place.id + ".png").loadFileAsData(b))
			files.add(lemus::ArtworkSpec::key(place.id), b);
	}
	return lemus::Artwork::load(files, spec);
}

std::unique_ptr<ProteusProcessor> make(lemus::Artwork artwork = {}, const juce::MemoryBlock *userBank = nullptr, bool expansion = false)
{
	const juce::MemoryBlock *w[8], *x[8];
	for (int i = 0; i < 8; i++) {
		w[i] = &g_waves[i];
		x[i] = &g_expansion[i];
	}
	auto p = std::make_unique<ProteusProcessor>(&g_low, &g_high, w, &g_font, std::move(artwork), userBank, expansion ? x : nullptr);
	p->setPlayConfigDetails(0, 2, kRate, kBlock);
	p->prepareToPlay(kRate, kBlock);
	return p;
}

juce::AudioBuffer<float> run(ProteusProcessor &p, double seconds, const std::vector<std::pair<int, juce::MidiMessage>> &events = {}, int channels = 2)
{
	const int n = int(seconds * kRate);
	juce::AudioBuffer<float> out(channels, n);
	out.clear();
	juce::MidiBuffer midi;
	for (int at = 0; at < n; at += kBlock)
	{
		const int len = std::min(kBlock, n - at);
		midi.clear();
		for (const auto &e : events)
			if (e.first >= at && e.first < at + len)
				midi.addEvent(e.second, e.first - at);
		juce::AudioBuffer<float> block(channels, len);
		p.processBlock(block, midi);
		for (int ch = 0; ch < channels; ++ch)
			out.copyFrom(ch, at, block, ch, 0, len);
	}
	return out;
}

float peakDb(const juce::AudioBuffer<float> &b, int from, int to, int chans = -1)
{
	float m = 0;
	for (int ch = 0; ch < (chans < 0 ? b.getNumChannels() : chans); ++ch)
		for (int i = from; i < to; ++i)
			m = std::max(m, std::abs(b.getSample(ch, i)));
	return 20 * std::log10(m + 1e-30f);
}

float rmsDb(const juce::AudioBuffer<float> &b, int from, int to, int chans = 2)
{
	double s = 0;
	for (int ch = 0; ch < chans; ++ch)
		for (int i = from; i < to; ++i)
			s += double(b.getSample(ch, i)) * b.getSample(ch, i);
	return float(10 * std::log10(s / (chans * (to - from)) + 1e-30));
}

std::vector<std::pair<int, juce::MidiMessage>> note(double at, double len, int key, int vel = 100, int channel = 1)
{
	return {{int(at * kRate), juce::MidiMessage::noteOn(channel, key, juce::uint8(vel))},
	        {int((at + len) * kRate), juce::MidiMessage::noteOff(channel, key)}};
}

std::vector<std::pair<int, juce::MidiMessage>> chord(double at, double len)
{
	std::vector<std::pair<int, juce::MidiMessage>> ev;
	for (int k : {60, 64, 67, 72})
		for (auto &e : note(at, len, k))
			ev.push_back(e);
	std::sort(ev.begin(), ev.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
	return ev;
}

// Presets 384-511 (board #217), three notes held a second on each: how many make no sound; -1, the
// knob didn't get there. By the DATA knob, as on the unit: the firmware's bank select stops at 2.
int silentOf384(ProteusProcessor &p)
{
	int silent = 0;
	for (int k = 0; k < 383; ++k)
	{
		p.turnKnob(1);
		run(p, 0.03);
	}
	for (int k = 0; k < 128; ++k)
	{
		p.turnKnob(1);
		run(p, 0.2);
		if (p.lcdLine(1).getIntValue() != 384 + k)
			return -1;
		std::vector<std::pair<int, juce::MidiMessage>> ev;
		for (int key : {48, 60, 72})
			ev.push_back({int(0.05 * kRate), juce::MidiMessage::noteOn(1, key, juce::uint8(100))});
		const auto out = run(p, 1.05, ev);
		silent += peakDb(out, 0, out.getNumSamples()) < -60.0f;
		run(p, 0.1, {{0, juce::MidiMessage::allNotesOff(1)}, {1, juce::MidiMessage::noteOff(1, 48)}, {2, juce::MidiMessage::noteOff(1, 60)}, {3, juce::MidiMessage::noteOff(1, 72)}});
		run(p, 1.0);
	}
	return silent;
}

void press(ProteusProcessor &p, proteus::Board::Key k)
{
	p.setPanelKey(k, true);
	run(p, 0.1);
	p.setPanelKey(k, false);
	run(p, 0.2);
}

// MIDI OUT (common_gotchas.md, "A long SysEx lost at MIDI OUT"): the events a host gets from these
// bytes, fed to `feed` in pieces of `piece` as blocks bring them.
using MidiEvents = std::vector<std::vector<uint8_t>>;
template <typename Feed>
MidiEvents feedMidiOut(Feed &&feed, const std::vector<uint8_t> &bytes, size_t piece)
{
	MidiEvents got;
	for (size_t at = 0; at < bytes.size(); at += piece) {
		juce::MidiBuffer midi;
		feed(bytes.data() + at, std::min(piece, bytes.size() - at), midi);
		for (const auto m : midi)
			got.emplace_back(m.data, m.data + m.numBytes);
	}
	return got;
}

// A SysEx of `size` bytes, F0 to F7, its data bytes counting up.
std::vector<uint8_t> testSysEx(size_t size)
{
	std::vector<uint8_t> v(size);
	for (size_t i = 0; i < size; ++i)
		v[i] = uint8_t((i * 7 + 3) & 0x7f);
	v.front() = 0xf0;
	v.back() = 0xf7;
	return v;
}

// What the plugin does with a real-time byte inside a SysEx: sends it on its own, ahead of the
// SysEx; leaves it out, as it does all real time; or (the unit sends no SysEx) not checked.
enum class RealTimeOut { Sent, LeftOut, NotChecked };

// Bytes as the UART sends them. A 20,000-byte SysEx between notes goes out whole, as one event, and
// the notes either side are right (the last by running status, where the plugin keeps it). One of
// kMaxSysex bytes goes out whole too, a note in the same block after it; one a byte longer is
// dropped up to its F7, and none of it is read as notes. A clock and active sensing inside a SysEx
// (the unit sending them meanwhile) never end up in it.
template <typename Feed>
void checkLongSysExOut(Feed &&feed, size_t maxSysex, bool runningStatus = true, RealTimeOut realTime = RealTimeOut::Sent)
{
	std::printf("MIDI OUT: a long SysEx\n");
	const auto sx = testSysEx(20000);
	std::vector<uint8_t> bytes = {0x90, 0x3c, 0x64};
	bytes.insert(bytes.end(), sx.begin(), sx.end());
	bytes.insert(bytes.end(), {0x90, 0x3e, 0x50});
	if (!runningStatus)
		bytes.push_back(0x90);
	bytes.insert(bytes.end(), {0x40, 0x60});
	MidiEvents want = {{0x90, 0x3c, 0x64}, sx, {0x90, 0x3e, 0x50}, {0x90, 0x40, 0x60}};
	auto got = feedMidiOut(feed, bytes, 31);
	std::printf("  %zu events, the second %zu bytes\n", got.size(), got.size() > 1 ? got[1].size() : size_t(0));
	check(got == want, "a 20,000-byte SysEx goes out whole, F0 to F7 in one event, and the notes either side are right");

	const auto most = testSysEx(maxSysex), over = testSysEx(maxSysex + 1);
	bytes = most;
	bytes.insert(bytes.end(), {0x90, 0x3c, 0x64});
	bytes.insert(bytes.end(), over.begin(), over.end());
	bytes.insert(bytes.end(), {0x80, 0x3c, 0x00});
	if (!runningStatus)
		bytes.push_back(0x80);
	bytes.insert(bytes.end(), {0x3e, 0x00});
	want = {most, {0x90, 0x3c, 0x64}, {0x80, 0x3c, 0x00}, {0x80, 0x3e, 0x00}};
	got = feedMidiOut(feed, bytes, 997);
	std::printf("  %zu events, the first %zu bytes\n", got.size(), got.empty() ? size_t(0) : got[0].size());
	check(got == want, "one of 65,535 bytes goes out whole; one a byte longer is dropped up to its F7, and none of it is read as notes");

	if (realTime == RealTimeOut::NotChecked)
		return;
	bytes = {0xf0, 0x43, 0x00, 0xf8, 0x7e, 0x01, 0xfe, 0x02, 0xf7, 0x90, 0xf8, 0x3c, 0x64};
	want = {{0xf0, 0x43, 0x00, 0x7e, 0x01, 0x02, 0xf7}, {0x90, 0x3c, 0x64}};
	if (realTime == RealTimeOut::Sent) {
		want.insert(want.begin() + 1, std::vector<uint8_t>{0xf8});
		want.insert(want.begin(), std::vector<uint8_t>{0xfe});
		want.insert(want.begin(), std::vector<uint8_t>{0xf8});
	}
	got = feedMidiOut(feed, bytes, 5);
	check(got == want, realTime == RealTimeOut::Sent ? "a clock and active sensing inside a SysEx or a note go out on their own, ahead of it, and both come whole"
	                                                 : "a clock and active sensing inside a SysEx or a note are left out of it, as all real time is");
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
#ifdef _WIN32
	_putenv_s("PROTEUS_SEED", "1");
#else
	setenv("PROTEUS_SEED", "1", 1);
#endif
	const juce::File dir(juce::String(LEMUS_PRIVATE_DIR) + "/roms/proteus");
	dir.getChildFile("ip485_901101.ic37").loadFileAsData(g_low);
	dir.getChildFile("ip486_901101.ic38").loadFileAsData(g_high);
	dir.getChildFile("hd44780_a00.bin").loadFileAsData(g_font);
	const char *names[8] = {"ip402_b0msb.bin", "ip382_b0lsb.bin", "ip403_b1msb.bin", "ip383_b1lsb.bin",
	                        "ip404_b2msb.bin", "ip384_b2lsb.bin", "ip405_b3msb.bin", "ip385_b3lsb.bin"};
	bool have = g_low.getSize() && g_high.getSize() && g_font.getSize();
	for (int i = 0; i < 8; i++)
		have = dir.getChildFile(names[i]).loadFileAsData(g_waves[i]) && have;
	if (!have)
	{
		std::printf("no Proteus ROMs in %s: skipped\n", dir.getFullPathName().toRawUTF8());
		return 0;
	}

	bool haveExpansion = true;
	const char *more[8] = {"ip705.bin", "ip505.bin", "ip706.bin", "ip506.bin", "ip707.bin", "ip507.bin", "ip708.bin", "ip508.bin"};
	for (int i = 0; i < 8; i++)
		haveExpansion = dir.getChildFile(more[i]).loadFileAsData(g_expansion[i]) && haveExpansion;

	if (argc > 3 && juce::String(argv[1]) == "--save-state")
	{
		auto q = make();
		const int preset = juce::String(argv[2]).getIntValue();
		std::vector<std::pair<int, juce::MidiMessage>> ev;
		// presets past 127 by bank select (controller 0: 0-2), as the manual's MIDI chart has it
		ev.push_back({0, juce::MidiMessage::controllerEvent(1, 0, preset / 128)});
		ev.push_back({int(0.05 * kRate), juce::MidiMessage::programChange(1, preset % 128)});
		run(*q, 0.5, ev);
		run(*q, 0.5);
		juce::MemoryBlock machineState;
		q->getStateInformation(machineState);
		// as the plugin saves it: the Lemus shell's ValueTree around the machine's own state
		juce::ValueTree shell("LEMUS");
		shell.setProperty("version", 1, nullptr);
		shell.setProperty("machine", "proteus", nullptr);
		shell.setProperty("state", machineState, nullptr);
		juce::MemoryBlock state;
		{
			juce::MemoryOutputStream out(state, false);
			shell.writeToStream(out);
		}
		juce::File(argv[3]).replaceWithData(state.getData(), state.getSize());
		std::printf("state on [%s] written to %s\n", q->lcdLine(1).toRawUTF8(), argv[3]);
		return 0;
	}

	std::printf("\nBoot\n");
	auto p = make();
	check(p->romsLoaded(), "it loads with the ROMs");
	run(*p, 0.5);
	std::printf("    [%s] [%s]\n", p->lcdLine(0).toRawUTF8(), p->lcdLine(1).toRawUTF8());
	check(p->lcdLine(1).startsWith("000 Stereo Piano"), "a new unit comes up initialized, on 000 Stereo Piano");
	{
		auto *vol = p->params().getParameter("volume");
		check(std::abs(vol->getValueForText("5.00") - 0.5f) < 1e-6f && vol->getText(vol->getValueForText("5.00"), 16) == "5.00",
		      "parameter text round-trips (\"5.00\" is VOLUME half way)");
	}
	if (argc > 2 && juce::String(argv[1]) == "--snapshot")
	{
		bool clean = false, help = false;
		float scale = 1.0f;
		for (int i = 3; i < argc; ++i)
		{
			clean = clean || juce::String(argv[i]) == "--clean";
			help = help || juce::String(argv[i]) == "--help";
			if (juce::String(argv[i]) == "--scale" && i + 1 < argc)
				scale = juce::String(argv[i + 1]).getFloatValue();
		}
		auto shown = make(clean ? lemus::Artwork{} : privateArtwork());
		run(*shown, 0.5, note(0.1, 0.3, 60));
		proteus::HardwareView view(*shown);
		view.setBounds(0, 0, proteus::HardwareView::kWidth, proteus::HardwareView::kHeight);
		view.showHelpForTests(help);
		juce::Image img(juce::Image::ARGB, int(std::ceil(float(proteus::HardwareView::kWidth) * scale)),
		                int(std::ceil(float(proteus::HardwareView::kHeight) * scale)), true);
		{
			juce::Graphics g(img);
			g.addTransform(juce::AffineTransform::scale(scale));
			view.refreshForSnapshot();
			view.paintEntireComponent(g, false);
		}
		juce::File(argv[2]).deleteFile();
		juce::FileOutputStream os{juce::File(argv[2])};
		juce::PNGImageFormat().writeImageToStream(img, os);
		std::printf("    panel drawn to %s\n", argv[2]);
	}

	if (haveExpansion)
	{
		std::printf("\nThe expansion\n");
		auto stock = make(), full = make({}, nullptr, true);
		juce::MemoryBlock was;
		stock->getStateInformation(was);
		const int without = silentOf384(*stock), with = silentOf384(*full);
		std::printf("    presets 384-511 with no sound: %d without its wave ROMs, %d with\n", without, with);
		check(without > 64 && with == 0, "all of presets 384-511 play with the expansion's wave ROMs");
		// the stock presets don't read them
		auto a = make(), b = make({}, nullptr, true);
		b->setStateInformation(was.getData(), int(was.getSize()));
		a->setStateInformation(was.getData(), int(was.getSize()));
		const auto x = run(*a, 2.0, chord(0.1, 1.0)), y = run(*b, 2.0, chord(0.1, 1.0));
		bool same = peakDb(x, 0, x.getNumSamples()) > -40.0f;
		for (int ch = 0; ch < 2; ++ch)
			same = same && std::equal(x.getReadPointer(ch), x.getReadPointer(ch) + x.getNumSamples(), y.getReadPointer(ch));
		check(same, "a session saved without them opens with them, and preset 000 is the same bit for bit");
	}
	else
		std::printf("\nThe expansion: no wave ROMs in the private folder, skipped\n");

	std::printf("\nPlaying\n");
	{
		auto a = run(*p, 4.0, chord(0.1, 2.0));
		const float rms = rmsDb(a, int(0.1 * kRate), int(1.1 * kRate)), pk = peakDb(a, int(0.1 * kRate), int(1.1 * kRate));
		std::printf("    the level standard's chord: %.2f dBFS RMS over its first second, peak %.2f dBFS\n", rms, pk);
		// one chord reads -19.3 to -17.1 dBFS by when it starts (machine.h, kVoltsToHost)
		check(std::abs(rms + 18.0f) < 1.5f, "C4 E4 G4 C5 at velocity 100: -18 dBFS RMS over the first second (within 1.5 dB)");
		check(peakDb(a, int(3.6 * kRate), int(4.0 * kRate)) < pk - 40, "it dies away after the note-offs");
		auto onset = [](bool sysex) {
			auto u = make();
			run(*u, 0.5);
			std::vector<std::pair<int, juce::MidiMessage>> ev;
			if (sysex)
			{
				std::vector<uint8_t> t(418, 0x10);
				t[0] = 0x7f, t[1] = 0x7f, t[2] = 0x08;
				ev.push_back({0, juce::MidiMessage::createSysExMessage(t.data(), int(t.size()))});
			}
			ev.push_back({0, juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
			const auto a = run(*u, 1.0, ev);
			for (int i = 0; i < a.getNumSamples(); i++)
				if (std::abs(a.getSample(0, i)) > 0.001f)
					return i;
			return -1;
		};
		const int plain = onset(false), after = onset(true);
		std::printf("    first note at %.1f ms; after a 420-byte tuning SysEx at %.1f ms\n", plain * 1000.0 / kRate, after * 1000.0 / kRate);
		check(plain >= 0 && after == plain, "a host's tuning SysEx doesn't delay the first note");
		check(plain >= 0 && plain < int(0.01 * kRate), "a note sounds within 10 ms of its note-on");
		{
			// 270 E-mu messages of 265 bytes at once, 71,550 bytes (the factory user bank is 256 of
			// them, 67,840 bytes): every byte goes on the line, so a note sent after them sounds once
			// the cable has carried them all, about 22.9 s later
			auto u = make();
			run(*u, 0.5);
			std::vector<std::pair<int, juce::MidiMessage>> ev;
			std::vector<uint8_t> t(263, 0x00);
			t[0] = 0x18, t[1] = 0x7f; // E-mu's, for a product that isn't a Proteus
			for (int i = 0; i < 270; ++i)
				ev.push_back({0, juce::MidiMessage::createSysExMessage(t.data(), int(t.size()))});
			ev.push_back({48, juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
			const auto a = run(*u, 24.5, ev);
			int at = 0;
			while (at < a.getNumSamples() && std::abs(a.getSample(0, at)) <= 0.001f)
				++at;
			const double sec = double(at) / kRate;
			std::printf("    a note after 71,550 bytes of SysEx sounds %.2f s in\n", sec);
			check(sec > 22.4 && sec < 23.5, "a note after 71,550 bytes of SysEx isn't lost: it sounds once they're through");
		}
	}
	std::printf("\nVOLUME\n");
	{
		auto a = make();
		run(*a, 0.5);
		const auto full = run(*a, 1.5, note(0.1, 1.0, 60));
		a->params().getParameter("volume")->setValueNotifyingHost(0.5f);
		run(*a, 0.5);
		const auto half = run(*a, 1.5, note(0.1, 1.0, 60));
		a->params().getParameter("volume")->setValueNotifyingHost(0.0f);
		run(*a, 0.5);
		const auto none = run(*a, 1.5, note(0.1, 1.0, 60));
		const float f = rmsDb(full, int(0.1 * kRate), int(1.1 * kRate)), h = rmsDb(half, int(0.1 * kRate), int(1.1 * kRate)),
		            z = rmsDb(none, int(0.1 * kRate), int(1.1 * kRate));
		std::printf("    full %.1f, half %.1f, down %.1f dBFS RMS\n", f, h, z);
		check(h < f - 1 && z < h - 10, "VOLUME turns it down (the firmware reads the pot's pulse)");
	}
	std::printf("\nThe panel\n");
	{
		auto a = make();
		run(*a, 0.5);
		for (int i = 0; i < 3; i++)
		{
			a->turnKnob(1);
			run(*a, 0.15);
		}
		run(*a, 0.3);
		std::printf("    [%s]\n", a->lcdLine(1).toRawUTF8());
		check(a->lcdLine(1).startsWith("003"), "three slow detents clockwise: preset 003");
		a->turnKnob(-1);
		run(*a, 0.3);
		check(a->lcdLine(1).startsWith("002"), "one counter-clockwise: 002");
		press(*a, proteus::Board::kMaster);
		run(*a, 0.3);
		std::printf("    MASTER: [%s] [%s], LEDs %x\n", a->lcdLine(0).toRawUTF8(), a->lcdLine(1).toRawUTF8(), unsigned(a->panelState().leds));
		check((a->panelState().leds & 1) != 0, "MASTER lights its LED");
		press(*a, proteus::Board::kMaster);
		run(*a, 0.3);
		check((a->panelState().leds & 1) == 0, "and MASTER again leaves the menu");
		// at rest the firmware blinks an underline cursor under the preset number in software (display
		// control 0E and 0C, 256 ms each): that cell may change, nothing else
		int moved = 0, other = 0;
		auto last = a->panelState();
		for (int i = 0; i < 90; i++)
		{
			run(*a, 1.0 / 30.0);
			const auto s = a->panelState();
			bool cursorCell = false, elsewhere = s.lcdOn != last.lcdOn || s.leds != last.leds;
			for (int ln = 0; ln < 2; ln++)
				for (int ps = 0; ps < 16; ps++)
					if (std::memcmp(s.lcd[ln][ps], last.lcd[ln][ps], 8) != 0)
					{
						const bool underline = std::memcmp(s.lcd[ln][ps], last.lcd[ln][ps], 7) == 0;
						(underline && ln == 1 && ps == 0 ? cursorCell : elsewhere) = true;
					}
			moved += cursorCell;
			other += elsewhere;
			last = s;
		}
		std::printf("    at rest over 3 s: the cursor's underline changed %d times, anything else %d\n", moved, other);
		check(other == 0 && moved >= 9 && moved <= 13, "at rest only the firmware's cursor blinks (an underline, every 256 ms)");
		const auto m = run(*a, 0.5, note(0.0, 0.2, 60));
		check((a->panelState().leds & 8) == 0, "the MIDI LED is out once the notes have passed");
		check((a->takeLedsLit() & 8) != 0, "its flash, shorter than a block, still reaches the panel");
		run(*a, 0.5);
		check((a->takeLedsLit() & 8) == 0, "once");
		(void)m;
	}
	std::printf("\nSleep\n");
	{
		auto q = make();
		run(*q, 0.5);
		auto quiet = run(*q, 1.0);
		const float hiss = peakDb(quiet, int(0.5 * kRate), quiet.getNumSamples());
		std::printf("    idle: asleep %d, peak %.1f dBFS (the output stage's hiss)\n", int(q->asleep()), hiss);
		check(q->asleep() && hiss < -95.0f, "idle, it sleeps; only the hiss runs on (under -95 dBFS)");
		auto a = run(*q, 2.0, note(0.0, 0.5, 64));
		check(peakDb(a, 0, int(0.5 * kRate)) > -40, "a note wakes it");
		auto fresh = make();
		auto b = run(*fresh, 3.5, note(1.5, 0.5, 64));
		const float pa = peakDb(a, 0, int(0.6 * kRate)), pb = peakDb(b, int(1.5 * kRate), int(2.1 * kRate));
		std::printf("    after sleep %.2f dB, never slept %.2f dB\n", pa, pb);
		check(std::abs(pa - pb) < 0.5f, "and sounds as it does without sleeping (peak within 0.5 dB)");
		run(*q, 25.0);
		check(q->asleep(), "it goes back to sleep once the tail has gone");
	}
	std::printf("\nSessions\n");
	{
		auto a = make();
		run(*a, 0.3, {{0, juce::MidiMessage::programChange(1, 5)}});
		run(*a, 0.5);
		auto ram = a->ram();
		juce::MemoryBlock state;
		a->getStateInformation(state);
		auto b = make();
		b->setStateInformation(state.getData(), int(state.getSize()));
		auto c = make();
		c->setStateInformation(state.getData(), int(state.getSize()));
		check(b->ram() == ram, "a session brings back the battery RAM");
		std::printf("    [%s] -> [%s]\n", a->lcdLine(1).toRawUTF8(), b->lcdLine(1).toRawUTF8());
		check(b->lcdLine(1) == a->lcdLine(1), "and the preset it was on");
		const auto rb = run(*b, 3.0, note(0.2, 1.0, 57));
		const auto rc = run(*c, 3.0, note(0.2, 1.0, 57));
		bool same = true;
		for (int ch = 0; ch < 2; ++ch)
			for (int i = 0; i < rb.getNumSamples(); ++i)
				same = same && rb.getSample(ch, i) == rc.getSample(ch, i);
		check(same, "the same session and MIDI give the same output, bit for bit");
	}
	std::printf("\nPOWER\n");
	{
		auto a = make();
		run(*a, 0.5);
		a->setPower(false);
		const auto off = run(*a, 1.0, note(0.1, 0.5, 60));
		bool zero = true;
		for (int i = 0; i < off.getNumSamples(); i++)
			zero = zero && off.getSample(0, i) == 0.0f && off.getSample(1, i) == 0.0f;
		check(!a->powered() && zero && !a->panelState().lcdOn, "off: silent, the LCD dark");
		juce::MemoryBlock state;
		a->getStateInformation(state);
		auto b = make();
		b->setStateInformation(state.getData(), int(state.getSize()));
		check(!b->powered(), "a session keeps it off");
		a->setPanelKey(proteus::Board::kMaster, true);
		a->setPanelKey(proteus::Board::kEdit, true);
		a->setPower(true);
		run(*a, 0.3);
		a->setPanelKey(proteus::Board::kMaster, false);
		a->setPanelKey(proteus::Board::kEdit, false);
		run(*a, 0.3);
		std::printf("    [%s] [%s]\n", a->lcdLine(0).toRawUTF8(), a->lcdLine(1).toRawUTF8());
		check(a->lcdLine(0).startsWith("DIAGNOSTICS"), "on with MASTER + EDIT held: the diagnostics");
		a->setPower(false);
		a->setPower(true);
		run(*a, 0.5);
		const auto blank = a->lcdLine(0).trim().isEmpty() && a->lcdLine(1).trim().isEmpty();
		run(*a, 1.0);
		const auto banner = a->lcdLine(0);
		run(*a, 1.0);
		std::printf("    at 0.5 s blank %d, at 1.5 s [%s], at 2.5 s [%s]\n", int(blank), banner.toRawUTF8(), a->lcdLine(1).toRawUTF8());
		check(blank && banner.startsWith("Proteus/1"), "on: it boots in real time, the LCD blank through the firmware's tests, then its banner");
		const auto on = run(*a, 2.0, note(0.1, 0.5, 60));
		check(a->powered() && a->lcdLine(1).startsWith("000") && peakDb(on, 0, on.getNumSamples()) > -50, "then the play screen, from its battery RAM, and it plays");
		auto w = make();
		run(*w, 0.05);
		check(w->lcdLine(1).startsWith("000"), "a plugin load is warm: the play screen at once");
	}
	std::printf("\nLCD address counter\n");
	{
		// 2-line mode: DDRAM runs 00-27h and 40h-67h, and the counter steps over the gap both ways
		proteus::Hd44780 lcd;
		lcd.reset();
		auto put = [&lcd](int offset, uint8_t v) {
			lcd.write(offset, v);
			lcd.advance(1000);
		};
		auto after = [&](uint8_t entry, int at) {
			put(0, entry);
			put(0, uint8_t(0x80 | at));
			put(1, 'x');
			return lcd.address();
		};
		put(0, 0x38);
		const int up27 = after(0x06, 0x27), up67 = after(0x06, 0x67), down40 = after(0x04, 0x40), down00 = after(0x04, 0x00);
		std::printf("    27h -> %02Xh, 67h -> %02Xh; down: 40h -> %02Xh, 00h -> %02Xh\n", up27, up67, down40, down00);
		check(up27 == 0x40 && up67 == 0x00 && down40 == 0x27 && down00 == 0x67, "the HD44780's counter wraps 27h -> 40h and 67h -> 00h, and back");
	}
	std::printf("\nFactory user presets\n");
	{
		juce::MemoryBlock bank;
		if (!dir.getChildFile("Proteus1XRPresets.syx").loadFileAsData(bank))
			std::printf("    no Proteus1XRPresets.syx in the private ROMs: skipped\n");
		else
		{
			auto name = [](ProteusProcessor &p, int preset) {
				run(p, 0.3, {{0, juce::MidiMessage::programChange(1, preset)}});
				run(p, 0.2);
				return p.lcdLine(1);
			};
			auto plain = make();
			const auto plain64 = name(*plain, 64);
			auto t0 = juce::Time::getMillisecondCounterHiRes();
			auto a = make({}, &bank);
			const double first = juce::Time::getMillisecondCounterHiRes() - t0;
			t0 = juce::Time::getMillisecondCounterHiRes();
			auto b = make({}, &bank);
			const double second = juce::Time::getMillisecondCounterHiRes() - t0;
			const auto a64 = name(*a, 64), a110 = name(*a, 110), a0 = name(*a, 0);
			std::printf("    without [%s]; with [%s] [%s] [%s]; first instance %.0f ms, second %.0f ms\n", plain64.toRawUTF8(), a64.toRawUTF8(),
			            a110.toRawUTF8(), a0.toRawUTF8(), first, second);
			check(plain64.startsWith("064 --Default--"), "without the file: 064 as the firmware's Initialize leaves it");
			check(a64.startsWith("064 FMstylePiano") && a110.startsWith("110 Hall2Strgs") && a0.startsWith("000 Stereo Piano"),
			      "with it: a new instance has E-mu's factory user presets (064 FM Style Piano, 110 Hall 2 Strings)");
			check(name(*b, 80).startsWith("080 VibrantPiano") && second < first / 2, "loaded once per process: the next instance takes the same RAM");
		}
	}
	std::printf("\nSUB jacks\n");
	{
		auto a = make();
		auto layout = a->getBusesLayout();
		layout.outputBuses.getReference(1) = juce::AudioChannelSet::stereo();
		layout.outputBuses.getReference(2) = juce::AudioChannelSet::stereo();
		check(a->setBusesLayout(layout), "SUB 1 and SUB 2 as stereo buses");
		a->enableAllBuses();
		a->prepareToPlay(kRate, kBlock);
		run(*a, 0.5, {}, 6);
		const auto r = run(*a, 2.0, chord(0.1, 1.0), 6);
		const float mainPk = peakDb(r, int(0.1 * kRate), int(1.1 * kRate), 2);
		float subPk = -300;
		for (int ch = 2; ch < 6; ++ch)
			for (int i = 0; i < r.getNumSamples(); ++i)
				subPk = std::max(subPk, 20 * std::log10(std::abs(r.getSample(ch, i)) + 1e-30f));
		std::printf("    main %.1f dBFS, subs %.1f dBFS\n", mainPk, subPk);
		check(mainPk > -20 && subPk < -90, "plugged, with every channel on MAIN: the main outputs play, the subs carry only hiss");
	}
	std::printf("\nStress\n");
	{
		auto a = make();
		std::mt19937 rng(1234);
		std::vector<std::pair<int, juce::MidiMessage>> ev;
		for (int i = 0; i < 1500; ++i)
		{
			const int at = int(std::uniform_real_distribution<double>(0.0, 30.0)(rng) * kRate);
			const int kind = int(rng() % 10), key = int(rng() % 128), val = int(rng() % 128), ch = 1 + int(rng() % 16);
			if (kind < 5)
				ev.push_back({at, juce::MidiMessage::noteOn(ch, key, juce::uint8(std::max(1, val)))});
			else if (kind < 8)
				ev.push_back({at, juce::MidiMessage::noteOff(ch, key)});
			else if (kind == 8)
				ev.push_back({at, juce::MidiMessage::pitchWheel(ch, int(rng() % 16384))});
			else
				ev.push_back({at, rng() % 4 == 0 ? juce::MidiMessage::programChange(ch, val) : juce::MidiMessage::controllerEvent(ch, int(rng() % 120), val)});
		}
		std::sort(ev.begin(), ev.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
		const auto r = run(*a, 32.0, ev);
		bool finite = true;
		float peak = 0;
		for (int ch = 0; ch < 2; ++ch)
			for (int i = 0; i < r.getNumSamples(); ++i)
			{
				finite = finite && std::isfinite(r.getSample(ch, i));
				peak = std::max(peak, std::abs(r.getSample(ch, i)));
			}
		std::printf("    peak %.1f dBFS\n", 20 * std::log10(peak + 1e-30f));
		check(finite && peak < 8.0f, "30 s of random notes, bends, controllers and program changes on 16 channels: finite, under +18 dBFS");
		const auto m = run(*a, 1.0, {}, 1);
		check(std::isfinite(m.getSample(0, 100)), "a mono output works");
	}
	{
		// The unit's biggest message out is a preset dump, 265 bytes (core/machine.h), so the long
		// SysEx goes in as the serial port's bytes.
		auto a = make();
		checkLongSysExOut([&](const uint8_t *b, size_t n, juce::MidiBuffer &m) { a->midiOutBytes(b, n, m); }, ProteusProcessor::kMaxSysex);
	}
	std::printf(g_failures ? "\n%d checks failed.\n" : "\nAll checks passed.\n", g_failures);
	return g_failures ? 1 : 0;
}
