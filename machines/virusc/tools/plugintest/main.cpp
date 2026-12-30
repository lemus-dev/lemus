// Headless test of the machine's processor. Needs the ROM from the private folder.
#include "HardwareView.h"
#include "PluginProcessor.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <thread>
#include <cstdio>
#include <functional>
#include <map>
#if !defined(_WIN32)
#include <sys/resource.h>
#include <time.h>
#endif

namespace {
int g_failures = 0;

void check(bool ok, const juce::String &what)
{
	std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8());
	if (!ok)
		++g_failures;
}

float render(VirusCProcessor &p, int blocks, juce::MidiBuffer midi = {}, std::vector<float> *out = nullptr)
{
	float peak = 0;
	juce::AudioBuffer<float> buffer(2, 480);
	for (int b = 0; b < blocks; ++b) {
		buffer.clear();
		juce::MidiBuffer m;
		if (b == 0)
			m = midi;
		p.processBlock(buffer, m);
		peak = juce::jmax(peak, buffer.getMagnitude(0, 480));
		if (out != nullptr)
			out->insert(out->end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + 480);
	}
	return peak;
}

// Renders `samples` in blocks of `block`.
void renderBy(VirusCProcessor &p, int samples, int block)
{
	juce::AudioBuffer<float> buffer(2, block);
	for (int done = 0; done < samples; done += block) {
		buffer.clear();
		juce::MidiBuffer none;
		p.processBlock(buffer, none);
	}
}

juce::MidiBuffer noteOn(int note)
{
	juce::MidiBuffer m;
	m.addEvent(juce::MidiMessage::noteOn(1, note, uint8_t(100)), 0);
	return m;
}

juce::MidiBuffer noteOff(int note)
{
	juce::MidiBuffer m;
	m.addEvent(juce::MidiMessage::noteOff(1, note), 0);
	return m;
}
// A key held for 0.15 s, then 0.2 s to let the firmware act on it. In the STORE dialog the firmware
// can miss a 0.1 s tap (docs/firmware.md, "Panel keys").
void press(VirusCProcessor &p, int row, int bit)
{
	p.setKey(row, bit, true);
	render(p, 15);
	p.setKey(row, bit, false);
	render(p, 20);
}

juce::MidiBuffer program(int bank, int number)
{
	juce::MidiBuffer m;
	m.addEvent(juce::MidiMessage::controllerEvent(1, 32, bank), 0);
	m.addEvent(juce::MidiMessage::programChange(1, number), 1);
	return m;
}

// A parameter change as the Virus takes it over MIDI: page A $70, B $71, C $72; part 0-15, or $40
// for the single program.
juce::MidiBuffer sysex(int page, int part, int param, int value)
{
	const uint8_t data[] = {0xf0, 0x00, 0x20, 0x33, 0x01, 0x10, uint8_t(page), uint8_t(part), uint8_t(param), uint8_t(value), 0xf7};
	juce::MidiBuffer m;
	m.addEvent(data, int(sizeof(data)), 0);
	return m;
}

// The processor with OUT 2 and OUT 3 on, and the side-chain input on or off.
void setJacks(VirusCProcessor &p, bool input)
{
	auto layout = p.getBusesLayout();
	layout.outputBuses.getReference(1) = juce::AudioChannelSet::stereo();
	layout.outputBuses.getReference(2) = juce::AudioChannelSet::stereo();
	layout.inputBuses.getReference(0) = input ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();
	p.setBusesLayout(layout);
}

// Renders `blocks` of 512 with every bus, the side-chain fed `inputHz` (0: silence) at -12 dB, or, with
// `stale`, the buffer's first two channels left holding that sine as a host may leave them with the
// side-chain off. Returns each of the six jacks' RMS over the last `measure` blocks, and the input's
// frequency's share of OUT 1 L.
struct Jacks {
	double rms[6]{};
	double toneOut1 = 0;
};
Jacks renderJacks(VirusCProcessor &p, int blocks, int measure, double inputHz, bool stale, juce::MidiBuffer first = {})
{
	Jacks j;
	const int channels = std::max(p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
	juce::AudioBuffer<float> buffer(std::max(channels, 2), 512);
	double phase = 0, re = 0, im = 0, power = 0;
	for (int b = 0; b < blocks; ++b) {
		buffer.clear();
		if (inputHz > 0 && (stale || p.getTotalNumInputChannels() > 0))
			for (int s = 0; s < 512; ++s) {
				const float x = 0.25f * float(std::sin(phase + 2 * juce::MathConstants<double>::pi * inputHz * s / 48000.0));
				buffer.setSample(0, s, x);
				buffer.setSample(1, s, x);
			}
		phase += 2 * juce::MathConstants<double>::pi * inputHz * 512 / 48000.0;
		juce::MidiBuffer m;
		if (b == 0)
			m = first;
		p.processBlock(buffer, m);
		if (b < blocks - measure)
			continue;
		for (int jack = 0; jack < 6; ++jack) {
			const int ch = p.getChannelIndexInProcessBlockBuffer(false, jack / 2, jack % 2);
			for (int s = 0; s < 512; ++s)
				j.rms[jack] += double(buffer.getSample(ch, s)) * buffer.getSample(ch, s);
		}
		for (int s = 0; s < 512; ++s) {
			const double x = buffer.getSample(0, s), t = 2 * juce::MathConstants<double>::pi * inputHz * double(b * 512 + s) / 48000.0;
			re += x * std::cos(t);
			im += x * std::sin(t);
			power += x * x;
		}
	}
	for (auto &r : j.rms)
		r = std::sqrt(r / (measure * 512.0));
	const double n = measure * 512.0;
	j.toneOut1 = power > 0 ? (2 * (re * re + im * im) / n) / power : 0;
	return j;
}

juce::String db(double rms) { return rms > 0 ? juce::String(20 * std::log10(rms), 1) + " dB" : "-inf"; }

juce::String programName(VirusCProcessor &p)
{
	char lcd[2][17];
	p.lcdText(lcd);
	return juce::String(lcd[0] + 2, 14).trimEnd();
}

// The LCD's two lines as the panel shows them (the firmware's own symbols as #), blank while it is off.
juce::String screen(VirusCProcessor &p)
{
	const auto lcd = p.lcd();
	if (!lcd.on || !p.displayShown())
		return {};
	juce::String s;
	for (int line = 0; line < 2; ++line) {
		for (int c = 0; c < 16; ++c)
			s << juce::String::charToString(uint8_t(lcd.text[line][c]) < 16 ? '#' : juce::juce_wchar(uint8_t(lcd.text[line][c])));
		s << (line == 0 ? " / " : "");
	}
	return s.trim() == "/" ? juce::String() : s;
}

// CPU seconds: this thread's, and the whole process's (-1 where not measured).
#if defined(_WIN32)
double threadCpu() { return -1; }
double processCpu() { return -1; }
#else
double threadCpu()
{
	timespec t{};
	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
	return double(t.tv_sec) + double(t.tv_nsec) * 1e-9;
}
double processCpu()
{
	rusage r{};
	getrusage(RUSAGE_SELF, &r);
	return double(r.ru_utime.tv_sec + r.ru_stime.tv_sec) + double(r.ru_utime.tv_usec + r.ru_stime.tv_usec) * 1e-6;
}
#endif

// POWER on, then the boot as a host plays it, in blocks of 480 at 48 kHz, until the audio thread has the board
// (at most 25 s). `paced`: after each block the worker is given the time to catch up (a live host has a core to
// spare for it and waits for the next block anyway); offline the processor waits for it itself. `lost`: a note
// sent this many seconds in. Times are seconds from POWER on, the end of the block that saw it.
struct PowerOn {
	double firstText = -1, ready = -1;
	float peak = 0;              // the output's until ready
	double worstBlockCpu = 0;    // the audio thread's most CPU in a block (ms) until ready
	bool neverAhead = true;      // after every block the worker's board no further than the frames played
	double workerShare = -1;     // the worker's CPU from 1.0 s to 4.5 s of the board's time, a share of a core
	juce::StringArray screens;   // each thing the LCD showed
};
PowerOn powerOn(VirusCProcessor &p, bool paced, double lost = -1, std::function<void(const juce::String &)> shownNow = {})
{
	PowerOn r;
	p.setPowered(true);
	if (paced) // the first block counts from the board's reset
		for (int i = 0; i < 100000 && p.poweringOn() && !p.powerPacing(); ++i)
			std::this_thread::sleep_for(std::chrono::microseconds(200));
	juce::AudioBuffer<float> buffer(2, 480);
	juce::String shown;
	double cpu0 = -1, worker0 = 0;
	const auto marked = [&](uint64_t frames, double s) { return frames >= uint64_t(s * virusc::kSampleRate); };
	for (int b = 0; b < int(25 * 100); ++b) {
		buffer.clear();
		juce::MidiBuffer m;
		if (lost >= 0 && b == int(lost * 100))
			m.addEvent(juce::MidiMessage::noteOn(1, 60, uint8_t(100)), 0);
		const double c0 = threadCpu();
		p.processBlock(buffer, m);
		r.worstBlockCpu = std::max(r.worstBlockCpu, (threadCpu() - c0) * 1000);
		if (!p.booted()) // offline the block that hands the board over plays it from there
			r.peak = std::max(r.peak, buffer.getMagnitude(0, 480));
		// (the worker's clock starts once it has the engine: 20-60 ms, or a rehearsal's seconds)
		for (int i = 0; paced && i < 100000 && p.poweringOn() && (!p.powerPacing() || p.powerFrames() < p.powerClock()); ++i)
			std::this_thread::sleep_for(std::chrono::microseconds(200));
		const double t = (b + 1) * 480 / 48000.0;
		if (p.poweringOn()) {
			r.neverAhead = r.neverAhead && p.powerFrames() <= p.powerClock() && p.powerLead() <= 0;
			// the worker's CPU: the process's less this thread's
			const auto frames = p.powerFrames();
			if (cpu0 < 0 && marked(frames, 1.0)) {
				cpu0 = processCpu() - threadCpu();
				worker0 = double(frames);
			} else if (cpu0 >= 0 && r.workerShare < 0 && marked(frames, 4.5))
				r.workerShare = (processCpu() - threadCpu() - cpu0) / ((double(frames) - worker0) / virusc::kSampleRate);
		}
		const auto now = screen(p);
		if (now != shown) {
			shown = now;
			if (now.isNotEmpty()) {
				r.screens.add(now);
				if (r.firstText < 0)
					r.firstText = t;
				if (shownNow)
					shownNow(now);
			}
		}
		if (p.booted()) {
			r.ready = t;
			break;
		}
	}
	if (cpu0 < 0 || processCpu() < 0)
		r.workerShare = -1;
	return r;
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
	check(got == want, "one of 65,529 bytes goes out whole; one a byte longer is dropped up to its F7, and none of it is read as notes");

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

int main()
{
	juce::ScopedJuceInitialiser_GUI gui;
	juce::MemoryBlock rom;
	if (!juce::File(VIRUSC_ROM).loadFileAsData(rom)) {
		std::printf("No ROM at %s: skipped.\n", VIRUSC_ROM);
		return 0;
	}


	juce::String freshA5; // A5 in a new instance's memory
	{
		// VC_ARTWORK: an artwork pack for the VC_SNAPSHOT picture.
		juce::MemoryBlock pack;
		if (const char *a = std::getenv("VC_ARTWORK"))
			juce::File(a).loadFileAsData(pack);
		VirusCProcessor p(&rom, lemus::Artwork::parse(&pack));
		p.prepareToPlay(48000.0, 480);
		p.waitForBoot();
		check(p.booted(), "the firmware boots to where it listens to MIDI");
		char lcd[2][17];
		render(p, 10);
		p.lcdText(lcd);
		check(lcd[0][2] == 'A' && lcd[0][3] == '0', "the LCD shows the first program: " + juce::String(lcd[0] + 2, 14));
		{
			// Read after every 64-sample block, as a host with small buffers does: a lit LED stays lit.
			// Idle on A0 nothing on the panel blinks (tools/viruscrun, VC_LEDWIN).
			float lo[virusc::Machine::kLedColumns][virusc::Machine::kLedLines], hi[virusc::Machine::kLedColumns][virusc::Machine::kLedLines];
			std::fill(&lo[0][0], &lo[0][0] + std::size(lo) * std::size(lo[0]), 1.0f);
			std::fill(&hi[0][0], &hi[0][0] + std::size(hi) * std::size(hi[0]), 0.0f);
			juce::AudioBuffer<float> small(2, 64);
			for (int b = 0; b < 750; ++b) {
				juce::MidiBuffer none;
				p.processBlock(small, none);
				float now[virusc::Machine::kLedColumns][virusc::Machine::kLedLines], lfo[2];
				p.ledState(now, lfo);
				for (int c = 0; c < virusc::Machine::kLedColumns; ++c)
					for (int l = 0; l < virusc::Machine::kLedLines; ++l) {
						lo[c][l] = std::min(lo[c][l], now[c][l]);
						hi[c][l] = std::max(hi[c][l], now[c][l]);
					}
			}
			int lit = 0, flicker = 0;
			for (int c = 0; c < virusc::Machine::kLedColumns; ++c)
				for (int l = 0; l < virusc::Machine::kLedLines; ++l) {
					lit += hi[c][l] > 0.5f;
					flicker += hi[c][l] > 0.5f && lo[c][l] < 0.3f;
				}
			check(lit > 10 && flicker == 0, juce::String("with 64-sample blocks the lit LEDs hold steady: ") + juce::String(flicker) +
			                                    " of " + juce::String(lit) + " flicker");
		}
		check(render(p, 100, noteOn(60)) > 0.01f, "a note sounds");
		{
			// The LFO RATE LEDs follow the LFOs, from the DSP's timers (A0's LFO 1 runs about 1.5 Hz).
			float lo = 1, hi = 0;
			for (int b = 0; b < 100; ++b) {
				render(p, 1);
				float now[virusc::Machine::kLedColumns][virusc::Machine::kLedLines], lfo[2];
				p.ledState(now, lfo);
				lo = std::min(lo, lfo[0]);
				hi = std::max(hi, lfo[0]);
			}
			check(hi > 0.8f && lo < 0.3f, juce::String("while it plays the LFO 1 RATE LED pulses: ") + juce::String(lo, 2) + " to " + juce::String(hi, 2));
		}
		{
			virusc::HardwareView view(p);
			render(p, 5);
			view.timerCallbackForTests();
			check(view.keyCount() == 35 && view.knobCount() == 32 && view.ledCount() == 69,
			      "the panel has its 35 keys, 32 knobs and 69 LEDs, each wired");
			// EXT IN on the bar: in a DAW it reports only, a click changes nothing
			const auto pill = juce::Point<float>(lemus::panel::Bar::kLeft + 8, float(virusc::HardwareView::kPanelHeight + virusc::HardwareView::kBarHeight / 2));
			auto click = [](juce::Component &c, juce::Point<float> at) {
				const auto now = juce::Time::getCurrentTime();
				const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0,
				                         &c, &c, now, at, now, 1, false);
				c.mouseDown(e);
				c.mouseUp(e);
			};
			click(view, pill);
			check(!p.standalone() && !p.inputPlugged() && !p.inputOn(), "in a DAW: no switch, and a click on EXT IN changes nothing (the DAW routes it)");
			{
				// The standalone app (lemus::StandaloneInputUser): EXT IN on the bar is the switch for
				// your audio input, both jacks one stereo input, and so is a click on either jack
				VirusCProcessor a(&rom);
				bool asked = false, want = false;
				a.connectStandaloneInput([&](bool on) { asked = true, want = on; });
				virusc::HardwareView av(a);
				av.timerCallbackForTests();
				check(a.standalone() && !a.inputPlugged(), "standalone: EXT IN L and R start with nothing in them");
				auto appShot = [&](const char *name) {
					if (const char *dir = std::getenv("VC_SNAPSHOT_APP")) {
						av.timerCallbackForTests();
						const auto image = av.createComponentSnapshot(av.getLocalBounds(), true, 1.0f);
						const auto file = juce::File(dir).getChildFile(name);
						file.deleteFile();
						juce::FileOutputStream out{file};
						juce::PNGImageFormat().writeImageToStream(image, out);
					}
				};
				appShot("app-off.png");
				click(av, pill);
				check(asked && want, "a click on EXT IN asks the app for its audio input");
				a.standaloneInputChanged(true);
				check(a.inputPlugged(), "and shows the cables once it's in");
				appShot("app-on.png");
				av.showRear(true);
				appShot("app-rear-on.png");
				click(av, av.rearJackForTests("rear_ext_in_r"));
				check(!want, "on the rear a click on EXT IN R pulls it out");
				a.standaloneInputChanged(false);
				appShot("app-rear-off.png");
				asked = false;
				click(av, av.rearJackForTests("rear_ext_in_l"));
				check(asked && want, "and one on EXT IN L plugs it in");
				a.standaloneInputChanged(false);
			}
			if (const char *png = std::getenv("VC_SNAPSHOT")) {
				view.showRear(std::getenv("VC_SNAPSHOT_REAR") != nullptr); // the rear view instead
				const char *scale = std::getenv("VC_SNAPSHOT_SCALE"); // screen pixels a view pixel (2)
				const auto image = view.createComponentSnapshot(view.getLocalBounds(), true, scale != nullptr ? float(std::atof(scale)) : 2.0f);
				juce::File(png).deleteFile();
				juce::FileOutputStream out{juce::File(png)};
				juce::PNGImageFormat().writeImageToStream(image, out);
			}
		}
		render(p, 100, noteOff(60));
		render(p, 1500);
		check(p.asleep(), "after the tail it sleeps");
		check(std::isinf(p.getTailLengthSeconds()), "an endless tail: hosts keep running a held arpeggio");
		std::vector<float> asleep;
		render(p, 50, {}, &asleep);
		bool zeros = true;
		for (float v : asleep)
			zeros = zeros && v == 0.0f;
		check(zeros, "asleep, the output is exact zeros");
		{
			const auto t0 = juce::Time::getMillisecondCounterHiRes();
			render(p, 1000);
			const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
			std::printf("      asleep: 10 s rendered in %.0f ms, %.1f %% of a core\n", ms, ms / 100.0);
		}
		check(render(p, 100, noteOn(62)) > 0.01f && !p.asleep(), "a note wakes it");
		render(p, 100, noteOff(62));

		{
			// Past the end of bank B, asleep: PARAMETER > (row 3 bit 5), then VALUE+ and ARP EDIT still answer.
			render(p, 100, program(1, 127));
			render(p, 1500);
			const bool slept = p.asleep();
			const auto before = programName(p);
			press(p, 3, 5);
			const auto bankC = programName(p);
			press(p, 3, 6);
			const auto next = programName(p);
			press(p, 0, 0);
			char lcd[2][17];
			p.lcdText(lcd);
			for (char &c : lcd[0])
				if (c == 0)
					c = '#'; // the firmware's own symbol 0 would end the string
			const auto arp = juce::String(lcd[0], 16);
			if (std::getenv("VC_DEBUG"))
				std::printf("      asleep %d: %s -> %s -> %s -> %s\n", slept, before.toRawUTF8(), bankC.toRawUTF8(), next.toRawUTF8(), arp.toRawUTF8());
			check(bankC.startsWith("C") && next != bankC && arp.contains("ARPEGGIATOR"),
			      "past B127 PARAMETER > goes to bank C and the keys still answer: " + before + " / " + bankC + " / " + next + " / " + arp.trim());
			press(p, 0, 0); // leave the ARP page
		}

		// STORE, VALUE+ five times, STORE: A0 into A5 (MAME's matrix: STORE row 2 bit 4, VALUE+ row 3 bit 6)
		render(p, 50, program(0, 5));
		freshA5 = programName(p);
		render(p, 100, program(0, 0));
		press(p, 2, 4);
		if (std::getenv("VC_DEBUG")) std::printf("      after STORE: %s\n", programName(p).toRawUTF8());
		for (int i = 0; i < 5; ++i) {
			press(p, 3, 6);
			if (std::getenv("VC_DEBUG")) std::printf("      after VALUE+: %s\n", programName(p).toRawUTF8());
		}
		press(p, 2, 4);
		if (std::getenv("VC_DEBUG")) std::printf("      after STORE: %s\n", programName(p).toRawUTF8());
		render(p, 250);
		render(p, 50, program(0, 5));
		check(programName(p) == "A5  AutoBendBC", "STORE puts A0 into A5: " + programName(p));
		render(p, 50, program(2, 5));
		check(programName(p) == "C5  B-SquareBC", "and leaves bank C, in flash, as it was: " + programName(p));

		juce::MemoryBlock state;
		p.getStateInformation(state);
		check(state.getSize() > 160000, "the state holds the RAM");

		VirusCProcessor q(&rom);
		q.prepareToPlay(48000.0, 480);
		q.setStateInformation(state.getData(), int(state.getSize()));
		q.waitForBoot();
		check(q.booted() && q.modelVersion() == VirusCProcessor::kModelVersion, "a session reloads, with its model version");
		check(render(q, 100, noteOn(60)) > 0.01f, "and plays");
		render(q, 50, program(0, 5));
		check(programName(q) == "A5  AutoBendBC", "the stored program is in the session: " + programName(q));
		{
			// Saved again while that session is still booting (a project saved within about 2.4 s of
			// opening it), the state keeps the memory the boot started from.
			VirusCProcessor r(&rom);
			r.prepareToPlay(48000.0, 480);
			r.setStateInformation(state.getData(), int(state.getSize()));
			juce::MemoryBlock during;
			r.getStateInformation(during);
			const bool booting = !r.booted();
			VirusCProcessor s(&rom);
			s.prepareToPlay(48000.0, 480);
			s.setStateInformation(during.getData(), int(during.getSize()));
			s.waitForBoot();
			render(s, 50, program(0, 5));
			check(booting && during.getSize() > 160000 && programName(s) == "A5  AutoBendBC",
			      "a state saved during a boot holds the RAM: " + juce::String(int(during.getSize() / 1024)) + " KB, " + programName(s));
		}

		// The rear panel's ON/OFF: off is silent and dark; on is a power-on, the firmware from reset in real time
		// with the battery's banks as they were: blank, OS 6.6 at 3.46 s, VIRUS C at 5.0 s, the program at 7.22 s,
		// when the firmware opens its UART (tools: the board alone). A worker runs the board, never past the frames
		// played; the audio thread does nothing meanwhile and the output is silent; a note before the UART is lost.
		q.setPowered(false);
		const float off = render(q, 20, noteOn(60));
		check(off == 0.0f && !q.displayShown(), "switched off it is silent and dark (" + juce::String(off) + ")");
		juce::MemoryBlock poweringOn;
		const auto on = [&] {
			q.setPowered(true);
			q.getStateInformation(poweringOn);
			q.setPowered(false);
			return powerOn(q, true, 6.5);
		}();
		check(poweringOn.getSize() > 160000, "a state saved while it boots after switching on holds the RAM");
		std::printf("      POWER on: the LCD from %.2f s (%s), the audio thread has the board at %.2f s; until then the output peaks at %s,\n"
		            "      the audio thread's most CPU in a block %.3f ms, the worker %.0f %% of a core through the DSP loader's polling\n",
		            on.firstText, on.screens.joinIntoString(" | ").toRawUTF8(), on.ready, db(on.peak).toRawUTF8(), on.worstBlockCpu,
		            on.workerShare * 100);
		check(on.firstText > 3.40 && on.firstText < 3.55 && on.screens[0].contains("OS 6.6") && on.screens.joinIntoString("|").contains("V I R U S   C"),
		      "POWER on boots in real time: the LCD blank, then OS 6.6 at " + juce::String(on.firstText, 2) + " s, then VIRUS C");
		check(on.ready > 7.15 && on.ready < 7.30 && on.peak == 0.0f,
		      "the audio thread has the board at " + juce::String(on.ready, 2) + " s, when the firmware listens; exact zeros until then");
		check(on.neverAhead, "the worker's board is never past the frames the audio thread has played");
		check(on.worstBlockCpu < 0.2 || on.worstBlockCpu < 0, "the audio thread does no boot work: its most CPU in a block " + juce::String(on.worstBlockCpu, 3) + " ms");
		{
			// then 0.1 s without notes (the note sent at 6.5 s doesn't come), and a second in 128-sample blocks from a
			// note: the first patch and the first note on the audio thread
			std::vector<float> after;
			render(q, 10, {}, &after);
			float floor = 0;
			for (float v : after)
				floor = std::max(floor, std::abs(v));
			float note = 0;
			double worst = 0;
			juce::AudioBuffer<float> small(2, 128);
			for (int b = 0; b < 375; ++b) {
				small.clear();
				juce::MidiBuffer m = b == 0 ? noteOn(64) : (b == 120 ? noteOff(64) : juce::MidiBuffer());
				const double b0 = threadCpu();
				q.processBlock(small, m);
				worst = std::max(worst, (threadCpu() - b0) * 1000);
				if (b < 40)
					note = std::max(note, small.getMagnitude(0, 128));
			}
			std::printf("      then the output peaks at %s for 0.1 s (the DACs' floor), a note then peaks at %s within 0.1 s;\n"
			            "      the audio thread's most CPU in a 128-sample block (2.67 ms) in that second %.2f ms\n",
			            db(floor).toRawUTF8(), db(note).toRawUTF8(), worst);
			check(floor < 0.001f && note > 0.01f, "MIDI before the firmware listens is lost (the note at 6.5 s: " + db(floor) +
			                                          "); a note sent once it has the board sounds (" + db(note) + ")");
		}
		render(q, 100);
		render(q, 50, program(0, 5));
		check(q.booted() && programName(q) == "A5  AutoBendBC", "switched on it boots with bank A as stored: " + programName(q));
		{
			// Offline (a bounce) the processor waits for the worker itself: the same boot, block for block.
			q.setPowered(false);
			q.setNonRealtime(true);
			const auto bounced = powerOn(q, false);
			q.setNonRealtime(false);
			if (std::getenv("VC_DEBUG"))
				std::printf("      offline: %.3f s, %.3f s, peak %s\n", bounced.firstText, bounced.ready, db(bounced.peak).toRawUTF8());
			check(std::abs(bounced.firstText - on.firstText) < 0.011 && std::abs(bounced.ready - on.ready) < 0.011 && bounced.peak == 0.0f,
			      "offline the same boot: the LCD from " + juce::String(bounced.firstText, 2) + " s, the board the audio thread's at " +
			          juce::String(bounced.ready, 2) + " s");
		}
		{
			// A plugin load is still warm: booted ahead, unheard, before any block is played.
			juce::MemoryBlock saved;
			q.getStateInformation(saved);
			VirusCProcessor w(&rom);
			w.prepareToPlay(48000.0, 480);
			w.waitForBoot();
			const auto t0 = juce::Time::getMillisecondCounterHiRes();
			w.setStateInformation(saved.getData(), int(saved.getSize()));
			w.waitForBoot();
			const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
			const bool warm = w.booted() && !w.poweringOn();
			render(w, 50, program(0, 5));
			check(warm && programName(w) == "A5  AutoBendBC", "a session load is still warm: booted ahead in " + juce::String(ms / 1000, 1) +
			                                                      " s before any block was played, " + programName(w));
		}
		{
			// The power-up combination (docs/firmware.md, "Panel keys"): ARP EDIT, DELAY EDIT and EFFECTS SELECT held
			// through the power-on clear the battery RAM, and banks A and B come back from the flash: A5 as new. Let
			// go when the LCD says so (held on through the restart, they start a RAM test and a key test).
			q.setPowered(false);
			for (const int bit : {0, 2, 4})
				q.setKey(0, bit, true);
			bool held = true;
			const auto reset = powerOn(q, true, -1, [&](const juce::String &shown) {
				if (held && shown.contains("Illegal RAM")) {
					for (const int bit : {0, 2, 4})
						q.setKey(0, bit, false);
					held = false;
				}
			});
			for (const int bit : {0, 2, 4})
				q.setKey(0, bit, false);
			render(q, 100);
			render(q, 50, program(0, 5));
			if (std::getenv("VC_DEBUG"))
				std::printf("      %s; DSP reboots %d, rehearsed %d\n", reset.screens.joinIntoString(" | ").toRawUTF8(),
				            q.machineForTests().dspReboots(), int(q.machineForTests().rehearsed()));
			check(reset.ready > 0 && reset.screens.joinIntoString("|").contains("Illegal RAM") && programName(q) == freshA5,
			      "POWER on holding ARP EDIT, DELAY EDIT and EFFECTS SELECT resets the RAM: \"Illegal RAM\", then A5 as new (" + programName(q) +
			          ") at " + juce::String(reset.ready, 2) + " s");
		}
	}

	{
		// Offline, as a host bounces, a new instance waits for its boot: a note at the very start sounds
		// within the first 100 ms. Live, the blocks before the boot are silent, and a bounce was too.
		VirusCProcessor p(&rom);
		p.setNonRealtime(true);
		p.prepareToPlay(48000.0, 480);
		const float early = render(p, 10, noteOn(60));
		check(early > 0.01f, "offline, a new instance waits for its boot: a note at the start sounds within 100 ms, peak " + db(early));
	}

	{
		// The firmware's biggest dump in one block, as a .syx of it comes: SYSTEM, MIDI DUMP TX, Total sends 403
		// dumps of 267 bytes, 107,601 bytes (the edit buffers, banks A and B, the multis: counted at this
		// firmware's MIDI OUT; the manual says what Total holds, not its size). The product byte here is 7F, not
		// the Virus's 01, so the firmware has no use for them and bank A is left alone. MIDI IN is a queue that
		// grows; every byte still goes on the line, so a note sent after them sounds once the cable has carried
		// them all, about 34.4 s later.
		const auto onset = [&rom](int dumps, juce::String &a1) {
			VirusCProcessor p(&rom);
			p.prepareToPlay(48000.0, 480);
			p.waitForBoot();
			render(p, 10);
			std::vector<uint8_t> d(265, 0x00);
			d[1] = 0x20, d[2] = 0x33, d[3] = 0x7f, d[4] = 0x10, d[5] = 0x10, d[6] = 0x01; // Access's dump into bank A, for a product that isn't a Virus
			juce::MidiBuffer m;
			for (int i = 0; i < dumps; ++i) {
				d[7] = uint8_t(i & 0x7f);
				m.addEvent(juce::MidiMessage::createSysExMessage(d.data(), int(d.size())), 0);
			}
			m.addEvent(juce::MidiMessage::noteOn(1, 60, uint8_t(100)), 0);
			std::vector<float> out;
			render(p, dumps > 0 ? 3500 : 20, m, &out);
			render(p, 50, program(0, 1));
			a1 = programName(p);
			size_t at = 0;
			while (at < out.size() && std::abs(out[at]) <= 0.01f)
				++at;
			return at < out.size() ? double(at) / 48000.0 : -1.0;
		};
		juce::String fresh, after;
		const double plain = onset(0, fresh), late = onset(403, after), due = 403 * 267 * 10.0 / 31250 + plain;
		std::printf("      a note sounds %.1f ms in; after 107,601 bytes of SysEx %.2f s in (due at %.2f s); A1 then %s\n", plain * 1000, late, due,
		            after.toRawUTF8());
		check(plain >= 0 && late >= 0 && std::abs(late - due) < 0.5 && after == fresh,
		      "a note after the firmware's Total dump (107,601 bytes of SysEx) sounds once the cable has carried it, at 31,250 baud: " +
		          juce::String(late, 2) + " s");
	}

	{
		// In tune: A4 on C126 "- Init -" (a plain saw) at 48 kHz, against Osirus's 440.53 Hz for the same program and
		// note. The DSP once fell behind real time and repeated samples, A4 at 419.6 Hz here (docs/firmware.md,
		// "Running the DSP"). Then a six-note chord on E73 PowerStrnJ: the DSP hands over every frame.
		VirusCProcessor p(&rom);
		p.prepareToPlay(48000.0, 512);
		p.waitForBoot();
		renderBy(p, 48000, 512);
		std::vector<float> out;
		juce::MidiBuffer m = program(2, 126);
		juce::AudioBuffer<float> buffer(2, 512);
		for (int b = 0; b < 300; ++b) {
			buffer.clear();
			juce::MidiBuffer now;
			if (b == 0)
				now = m;
			if (b == 50)
				now.addEvent(juce::MidiMessage::noteOn(1, 69, uint8_t(100)), 0);
			p.processBlock(buffer, now);
			if (b >= 80 && b < 80 + 94)
				out.insert(out.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + 512);
		}
		double best = 0, bestF = 0;
		for (double f = 430; f <= 450; f += 0.01) {
			double re = 0, im = 0;
			for (size_t i = 0; i < out.size(); ++i) {
				const double w = 0.5 - 0.5 * std::cos(2 * juce::MathConstants<double>::pi * double(i) / double(out.size()));
				re += w * out[i] * std::cos(2 * juce::MathConstants<double>::pi * f * double(i) / 48000.0);
				im += w * out[i] * std::sin(2 * juce::MathConstants<double>::pi * f * double(i) / 48000.0);
			}
			if (re * re + im * im > best) {
				best = re * re + im * im;
				bestF = f;
			}
		}
		const double cents = 1200 * std::log2(bestF / 440.53);
		check(std::abs(cents) < 3, "A4 on \"- Init -\" plays at " + juce::String(bestF, 2) + " Hz, " + juce::String(cents, 1) + " cents from Osirus");
		render(p, 50, program(4, 73));
		juce::MidiBuffer chord;
		for (int n : {50, 53, 57, 62, 65, 69})
			chord.addEvent(juce::MidiMessage::noteOn(1, n, uint8_t(100)), 0);
		const auto missed = p.machineForTests().framesMissed();
		render(p, 200, chord);
		check(p.machineForTests().framesMissed() == missed, "under a six-note chord the DSP hands over every frame: " +
		                                                         juce::String(int64_t(p.machineForTests().framesMissed() - missed)) + " missed");
	}

	{
		// The rear panel's jacks, as the firmware routes to them, on C126 "- Init -" with OUT 2 and OUT 3 on.
		// SECOND OUTPUT (page C 45: 0 off, then OUT 1 L ... AUX 2 R; 5 is OUT 2 L+R) at balance 127 (page B 58)
		// moves the single program to OUT 2; in MULTI mode (page C 122 = 1), part 0's OUTPUT SELECT (page C 41:
		// 7 is OUT 3 L+R) moves it to OUT 3. Then the side-chain: INPUT Static (page A 101 = 2) on IN L+R
		// (page A 102 = 1) plays a 1 kHz sine through the filters; with the side-chain off, the buffer's
		// first two channels hold that sine as Live leaves them, and nothing of it is heard.
		const auto fresh = [&rom](VirusCProcessor &p, bool input) {
			setJacks(p, input);
			p.prepareToPlay(48000.0, 512);
			p.waitForBoot();
			renderBy(p, 48000, 512);
			renderJacks(p, 20, 1, 0, false, program(2, 126));
		};
		const auto jacks = [](const Jacks &j) {
			juce::String s;
			for (double r : j.rms)
				s << " " << db(r);
			return s;
		};
		const auto only = [](const Jacks &j, int pair) {
			for (int jack = 0; jack < 6; ++jack)
				if ((jack / 2 == pair) != (j.rms[jack] > 0.01))
					return false;
			return true;
		};
		{
			VirusCProcessor p(&rom);
			fresh(p, false);
			renderJacks(p, 20, 1, 0, false, sysex(0x72, 0, 45, 5));
			renderJacks(p, 20, 1, 0, false, sysex(0x71, 0x40, 58, 127));
			const auto j = renderJacks(p, 60, 40, 0, false, noteOn(57));
			check(only(j, 1), "SECOND OUTPUT to OUT 2 L+R: the note is on OUT 2 only (OUT 1 L to OUT 3 R:" + jacks(j) + ")");
		}
		{
			VirusCProcessor p(&rom);
			fresh(p, false);
			renderJacks(p, 20, 1, 0, false, sysex(0x72, 0, 122, 1));
			renderJacks(p, 20, 1, 0, false, sysex(0x72, 0, 41, 7));
			const auto j = renderJacks(p, 60, 40, 0, false, noteOn(57));
			check(only(j, 2), "MULTI part 0 to OUT 3 L+R: the note is on OUT 3 only (" + jacks(j).trim() + ")");
		}
		for (bool on : {true, false}) {
			VirusCProcessor p(&rom);
			fresh(p, on);
			renderJacks(p, 20, 1, 0, false, sysex(0x70, 0x40, 101, 2));
			renderJacks(p, 20, 1, 0, false, sysex(0x70, 0x40, 102, 1));
			renderJacks(p, 100, 1, 0, false); // asleep by now: the input wakes it
			const bool silent = !p.inputPlugged();
			const auto j = renderJacks(p, 60, 40, 1000, !on);
			check(silent && p.inputPlugged() == on, on ? "the side-chain on with nothing in it shows no cables in EXT IN; its sound puts them in"
			                                           : "the side-chain off: no cables in EXT IN, whatever the buffer holds");
			if (on)
				check(j.rms[0] > 0.01 && j.toneOut1 > 0.9, "INPUT Static on IN L+R: the side-chain's 1 kHz is on OUT 1 at " + db(j.rms[0]) + ", " +
				                                                 juce::String(100 * j.toneOut1, 1) + " % of it at 1 kHz");
			else
				// what is left is INPUT Static's own floor, about -98 dB
				check(j.rms[0] < 1e-4 && j.toneOut1 < 0.01, "with the side-chain off, what the host leaves in the buffer isn't heard: OUT 1 at " +
				                                                db(j.rms[0]) + ", " + juce::String(100 * j.toneOut1, 2) + " % of it at 1 kHz");
		}
	}

	if (const char *in = std::getenv("VC_SHELL_IN"); in != nullptr) {
		// Tool: VC_SHELL_IN, a Lemus plugin state (its ValueTree), comes back as VC_SHELL_OUT with the Virus
		// in it routed by VC_ROUTE: "second" (SECOND OUTPUT to OUT 2 L+R, balance 127), "multi" (MULTI,
		// part 0 to OUT 3 L+R) or "input" (C126 "- Init -" with INPUT Static on IN L+R). Prints where a note
		// goes after a reload of that state, or, for "input", where a 1 kHz side-chain goes.
		const juce::String route(std::getenv("VC_ROUTE"));
		const bool multi = route == "multi", input = route == "input";
		VirusCProcessor p(&rom);
		setJacks(p, input);
		p.prepareToPlay(48000.0, 512);
		p.waitForBoot();
		renderBy(p, 48000, 512);
		if (input) {
			renderJacks(p, 20, 1, 0, false, program(2, 126));
			renderJacks(p, 20, 1, 0, false, sysex(0x70, 0x40, 101, 2));
			renderJacks(p, 20, 1, 0, false, sysex(0x70, 0x40, 102, 1));
		} else if (multi) {
			renderJacks(p, 20, 1, 0, false, sysex(0x72, 0, 122, 1));
			renderJacks(p, 20, 1, 0, false, sysex(0x72, 0, 41, 7));
		} else {
			renderJacks(p, 20, 1, 0, false, sysex(0x72, 0, 45, 5));
			renderJacks(p, 20, 1, 0, false, sysex(0x71, 0x40, 58, 127));
		}
		renderJacks(p, 100, 1, 0, false);
		juce::MemoryBlock machine;
		p.getStateInformation(machine);
		VirusCProcessor q(&rom);
		setJacks(q, input);
		q.prepareToPlay(48000.0, 512);
		q.setStateInformation(machine.getData(), int(machine.getSize()));
		q.waitForBoot();
		renderBy(q, 48000, 512);
		const auto j = input ? renderJacks(q, 60, 40, 1000, false) : renderJacks(q, 60, 40, 0, false, noteOn(57));
		std::printf(input ? "after a reload, a 1 kHz side-chain:" : "after a reload, a note:");
		for (double r : j.rms)
			std::printf(" %s", db(r).toRawUTF8());
		std::printf("\n");
		juce::MemoryBlock shell;
		juce::File(in).loadFileAsData(shell);
		auto tree = juce::ValueTree::readFromData(shell.getData(), shell.getSize());
		std::printf("shell state: %s, machine %s\n", tree.getType().toString().toRawUTF8(), tree["machine"].toString().toRawUTF8());
		tree.setProperty("state", machine, nullptr);
		juce::MemoryOutputStream out;
		tree.writeToStream(out);
		juce::File(std::getenv("VC_SHELL_OUT")).replaceWithData(out.getData(), out.getDataSize());
		return 0;
	}

	{
		// The SYSTEM menu's STORE TO FLASH: RAM bank A over flash bank E. The firmware parks the 64 KB sector
		// (E and F) in the DSP, swaps the RAM in as code with P1.0 and runs its flash programmer from there
		// (docs/firmware.md, "Store to flash"). Bank A is a copy of bank C, so E0 becomes "AutoBendBC" and
		// F, in the same sector, stays as it was. The written sector is in the session. Before, the DSP
		// ran off into a bootstrap ROM the engine doesn't have and took the host down with it.
		VirusCProcessor p(&rom);
		setJacks(p, false);
		p.prepareToPlay(48000.0, 512);
		p.waitForBoot();
		renderBy(p, 48000, 512);
		juce::String page;
		for (int i = 0; i < 8 && page != "STORE TO FLASH"; ++i) {
			press(p, 1, 3); // SYSTEM: RANDOM, MIDI DUMP TX, MIDI, PURE TUNING, SYSTEM, STORE TO FLASH
			char lcd[2][17];
			p.lcdText(lcd);
			page = juce::String(lcd[0] + 2, 14).trimEnd();
		}
		press(p, 3, 6); // VALUE+: to bank D
		press(p, 3, 6); // and E
		char lcd[2][17];
		p.lcdText(lcd);
		const juce::String target = juce::String(lcd[1], 16).trimEnd();
		press(p, 2, 4); // STORE: "New ROM-Bank? [VAL+] execute!"
		press(p, 3, 6); // VALUE+
		juce::String result;
		for (int s = 0; s < 40 && !result.contains("OK"); ++s) {
			renderBy(p, 48000, 512);
			p.lcdText(lcd);
			result = juce::String(lcd[0], 16).trim() + " " + juce::String(lcd[1], 16).trim();
		}
		renderBy(p, 48000 * 15, 512); // the firmware starts again and boots the DSP
		render(p, 50, program(4, 0));
		const auto e0 = programName(p);
		render(p, 50, program(5, 0));
		const auto f0 = programName(p);
		render(p, 50, program(2, 126));
		const auto j = renderJacks(p, 60, 40, 0, false, noteOn(57));
		check(page == "STORE TO FLASH" && result.contains("OK!") && e0 == "E0  AutoBendBC" && f0 == "F0  7thHeavnJS" && j.rms[0] > 0.01,
		      "STORE TO FLASH (" + target + "): \"" + result + "\", then " + e0 + ", " + f0 + " as it was, C126 plays at " + db(j.rms[0]));
		juce::MemoryBlock state;
		p.getStateInformation(state);
		VirusCProcessor q(&rom);
		q.prepareToPlay(48000.0, 480);
		q.setStateInformation(state.getData(), int(state.getSize()));
		juce::MemoryBlock during;
		q.getStateInformation(during);
		const bool booting = !q.booted();
		q.waitForBoot();
		render(q, 50, program(4, 0));
		check(programName(q) == "E0  AutoBendBC" && state.getSize() > 200000,
		      "the written sector is in the session: " + programName(q) + ", the state " + juce::String(int(state.getSize() / 1024)) + " KB");
		check(booting && during.getSize() > 200000,
		      "and in a state saved during the boot: " + juce::String(int(during.getSize() / 1024)) + " KB");
	}

	{
		// Several instances: two processors on two threads at once render what one renders alone, sample for
		// sample (no state shared between them: the engine, the recompiler, the board).
		const auto play = [](VirusCProcessor &p, std::vector<float> &out) {
			p.prepareToPlay(48000.0, 512);
			p.waitForBoot();
			render(p, 20, program(2, 126));
			render(p, 300, noteOn(57), &out);
		};
		std::vector<float> alone, a, b;
		{
			VirusCProcessor p(&rom);
			play(p, alone);
		}
		{
			VirusCProcessor p(&rom), q(&rom);
			std::thread t([&] { play(q, b); });
			play(p, a);
			t.join();
		}
		check(!alone.empty() && a == alone && b == alone, "two instances at once on two threads render what one renders alone, sample for sample");
	}

	{
		// VALUE+ pressed 30 times, sleeping between, at 48 kHz in 512-sample blocks: before P3.2 carried
		// the host port's HREQ, the DSP's unasked words piled up, the firmware read them as answers to
		// its patch uploads, and at about the 20th press it waited for an answer for good.
		VirusCProcessor p(&rom);
		p.prepareToPlay(48000.0, 512);
		p.waitForBoot();
		renderBy(p, 48000, 512);
		int advanced = 0;
		auto last = programName(p);
		for (int i = 0; i < 30; ++i) {
			p.setKey(3, 6, true);
			renderBy(p, 7200, 512);
			p.setKey(3, 6, false);
			renderBy(p, 12000 + 2400 * (i % 7), 512);
			const auto now = programName(p);
			advanced += now != last;
			last = now;
		}
		check(advanced == 30, "VALUE+ steps through 30 programs: " + juce::String(advanced) + ", at " + last);
	}

	{
		// The DSP engine kept across a boot (docs/firmware.md, "The recompiler at run time"): a board with an engine
		// that has rehearsed (Machine::rehearse) against a board with a new one. After the boot the same state, bit
		// for bit (the DSP's memories, registers and instruction count, the battery RAM, the 80C515); then the same
		// frames through notes, chords, every knob swept, program changes and a SysEx parameter. (Past the boot the
		// two can end a frame at different instructions, as blocks compiled around the addresses the rehearsal made
		// volatile run in other steps; what they put out is the same.) With each one's slowest frame.
		const auto *bytes = static_cast<const uint8_t *>(rom.getData());
		const auto boot = [](virusc::Machine &m, bool kept) {
			while (m.frames() < uint64_t(60 * virusc::kSampleRate) && !(m.mcu().scon() & 0x10))
				m.runFrame();
			if (kept)
				m.keptCodeChecked();
			for (int i = 0; i < int(virusc::kSampleRate / 2); ++i)
				m.runFrame();
			m.warmUp();
			if (kept)
				m.keptCodeSettled();
		};
		auto cold = std::make_unique<virusc::Machine>(), rehearsal = std::make_unique<virusc::Machine>(), kept = std::make_unique<virusc::Machine>();
		for (auto *m : {cold.get(), rehearsal.get(), kept.get()})
			m->setRom(bytes, rom.getSize());
		cold->powerOn();
		boot(*cold, false);
		rehearsal->powerOn();
		boot(*rehearsal, false);
		rehearsal->rehearse();
		kept->powerOn(*rehearsal);
		boot(*kept, true);
		const bool sameBoot = cold->stateHash() == kept->stateHash();

		// the workload: a note every 0.2 s (chords from 2 s), each knob up and down in 0.15 s from 3 s, program
		// changes and a SysEx parameter after that, frame by frame on both
		struct Step {
			uint64_t frame;
			std::vector<uint8_t> midi;
			int knob = -1, value = 0;
		};
		std::vector<Step> steps;
		const auto at = [](double s) { return uint64_t(s * virusc::kSampleRate); };
		for (int i = 0; i < 70; ++i) {
			const auto n = uint8_t(36 + (i * 7) % 49);
			const bool chord = i >= 10 && i < 15;
			for (int k = 0; k < (chord ? 3 : 1); ++k) {
				steps.push_back({at(0.2 * i), {0x90, uint8_t(n + 4 * k), 100}});
				steps.push_back({at(0.2 * i + 0.15), {0x80, uint8_t(n + 4 * k), 0}});
			}
		}
		for (int knob = 0; knob < virusc::kKnobs; ++knob)
			for (int s = 0; s <= 20; ++s)
				steps.push_back({at(3.0 + 0.15 * knob + 0.0075 * s), {}, knob, s <= 10 ? 127 * s / 10 : 127 * (20 - s) / 10});
		for (int knob = 0; knob < virusc::kKnobs; ++knob)
			steps.push_back({at(7.9), {}, knob, knob == 2 ? 127 : 64});
		const int programs[][2] = {{0, 1}, {0, 3}, {2, 5}, {5, 69}, {7, 102}};
		for (int i = 0; i < 5; ++i)
			steps.push_back({at(8.0 + 0.6 * i), {0xb0, 0x20, uint8_t(programs[i][0]), 0xc0, uint8_t(programs[i][1])}});
		steps.push_back({at(11.0), {0xf0, 0x00, 0x20, 0x33, 0x01, 0x10, 0x70, 0x40, 40, 20, 0xf7}});
		std::stable_sort(steps.begin(), steps.end(), [](const Step &a, const Step &b) { return a.frame < b.frame; });

		uint64_t differing = 0, worstCold = 0, worstKept = 0;
		const uint64_t frames = at(12.0);
		size_t next = 0;
		for (uint64_t f = 0; f < frames; ++f) {
			for (; next < steps.size() && steps[next].frame <= f; ++next)
				for (auto *m : {cold.get(), kept.get()}) {
					if (steps[next].knob >= 0)
						m->setKnob(steps[next].knob, steps[next].value);
					for (const auto b : steps[next].midi)
						m->midiIn(b);
				}
			const auto c0 = std::chrono::steady_clock::now();
			cold->runFrame();
			const auto c1 = std::chrono::steady_clock::now();
			kept->runFrame();
			const auto c2 = std::chrono::steady_clock::now();
			worstCold = std::max(worstCold, uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(c1 - c0).count()));
			worstKept = std::max(worstKept, uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(c2 - c1).count()));
			for (int j = 0; j < virusc::Machine::kOutputs; ++j)
				differing += cold->out(j) != kept->out(j);
		}
		check(sameBoot && differing == 0,
		      juce::String("a board with a rehearsed DSP engine boots to a new engine's state (") + (sameBoot ? "the same" : "DIFFERENT") +
		          ") and plays the same, frame for frame: " + juce::String(int64_t(differing)) +
		          " samples differ in 12 s of notes, knobs, programs; slowest frame " + juce::String(worstCold / 1000.0, 2) +
		          " ms with a new engine, " + juce::String(worstKept / 1000.0, 2) + " ms rehearsed");
	}

	{
		// MIDI OUT (common_gotchas.md, "A long SysEx lost at MIDI OUT"). A message still coming at a
		// block's end waits for the next. The plugin passes no running status on.
		VirusCProcessor p(&rom);
		checkLongSysExOut([&](const uint8_t *b, size_t n, juce::MidiBuffer &m) { p.midiOutBytes(b, n, m); }, VirusCProcessor::kMaxSysex, false);
	}
	{
		// The unit's biggest message is a single dump, 267 bytes (docs/firmware.md, "MIDI out"): its
		// bytes take about 9 blocks. The SYSTEM menu's MIDI DUMP TX, started with STORE, sends one,
		// and the host gets it whole, with nothing else. Before, it got a lone F7.
		VirusCProcessor p(&rom);
		setJacks(p, false);
		p.prepareToPlay(48000.0, 512);
		p.waitForBoot();
		renderBy(p, 48000, 512);
		juce::String page;
		for (int i = 0; i < 8 && page != "MIDI DUMP TX"; ++i) {
			press(p, 1, 3); // SYSTEM: RANDOM, MIDI DUMP TX, ...
			char lcd[2][17];
			p.lcdText(lcd);
			page = juce::String(lcd[0] + 2, 14).trimEnd();
		}
		check(page == "MIDI DUMP TX", "SYSTEM shows MIDI DUMP TX: " + page);
		MidiEvents out;
		const auto pump = [&](int blocks) {
			juce::AudioBuffer<float> buffer(2, 480);
			for (int b = 0; b < blocks; ++b) {
				buffer.clear();
				juce::MidiBuffer m;
				p.processBlock(buffer, m);
				for (const auto e : m)
					out.emplace_back(e.data, e.data + e.numBytes);
			}
		};
		p.setKey(2, 4, true); // STORE
		pump(15);
		p.setKey(2, 4, false);
		pump(100);
		const std::vector<uint8_t> head = {0xf0, 0x00, 0x20, 0x33, 0x01, 0x00, 0x10, 0x00, 0x7f};
		const bool one = out.size() == 1 && out[0].size() == 267 && std::equal(head.begin(), head.end(), out[0].begin()) && out[0].back() == 0xf7 &&
		                 std::all_of(out[0].begin() + 1, out[0].end() - 1, [](uint8_t b) { return b < 0x80; });
		std::printf("    %zu events, the first %zu bytes\n", out.size(), out.empty() ? size_t(0) : out[0].size());
		check(one, "MIDI DUMP TX: the single dump reaches the host whole, F0 00 20 33 01 00 10 00 7F, 256 data bytes, checksum, F7, and nothing else");
	}

	{
		// SYNC: the DAW as MIDI clock (host/TempoSync.h). The arpeggiator's steps at MIDI OUT, a chord a beat, each
		// pressed as the last is let go.
		struct Daw final : juce::AudioPlayHead {
			bool playing = false;
			double ppq = 0, bpm = 97;
			juce::Optional<PositionInfo> getPosition() const override
			{
				PositionInfo i;
				i.setIsPlaying(playing);
				i.setPpqPosition(ppq);
				i.setBpm(bpm);
				i.setTimeSignature(TimeSignature{4, 4});
				return i;
			}
		} daw;
		VirusCProcessor p(&rom);
		p.setPlayHead(&daw);
		p.prepareToPlay(48000.0, 64);
		p.waitForBoot();
		check(p.synced() && p.getLatencySamples() == 557, "SYNC is on in a new instance, with 11.6 ms of latency: " + juce::String(p.getLatencySamples()));
		struct Step {
			double at; // ms since the count began
			int note;
		};
		std::vector<Step> steps;
		int64_t count = 0;
		std::map<int64_t, std::vector<juce::MidiMessage>> due;
		auto run = [&](double seconds) {
			juce::AudioBuffer<float> buffer(2, 64);
			for (int b = 0; b < int(seconds * 750); ++b, count += 64) {
				buffer.clear();
				juce::MidiBuffer m;
				for (auto e = due.lower_bound(count); e != due.end() && e->first < count + 64; ++e)
					for (const auto &msg : e->second)
						m.addEvent(msg, int(e->first - count));
				p.processBlock(buffer, m);
				for (const auto e : m)
					if (const auto msg = e.getMessage(); msg.isNoteOn())
						steps.push_back({double(count + e.samplePosition) / 48, msg.getNoteNumber()});
				if (daw.playing)
					daw.ppq += 64 * daw.bpm / 60 / 48000;
			}
		};
		for (const auto &[page, number, value] : {std::array<int, 3>{0x72, 96, 1}, {0x71, 1, 1}, {0x71, 2, 0}, {0x71, 4, 0}, {0x71, 16, 38}, {0x71, 17, 3}}) { // sent at MIDI OUT; up, plain, no HOLD, 101 BPM, 16ths
			render(p, 1, sysex(page, page == 0x71 ? 0x40 : 0, number, value));
			render(p, 5);
		}
		auto play = [&](double bpm, double from, int beats, int keys, double past = 0, double tolerance = 15) { // how many steps were wrong, and the latest; the DAW starts so many ms past there
			daw.playing = false;
			daw.bpm = bpm;
			run(0.6);
			steps.clear();
			due.clear();
			daw.playing = true;
			const double beat = 60 / bpm;
			daw.ppq = from + past / 1000 / beat;
			const auto base = count, grid = base - int64_t(std::llround(past * 48));
			const auto on = [&](double seconds) { return std::max(base, grid + int64_t(std::llround(seconds * 48000))); };
			for (int b = 0; b <= beats; ++b)
				for (int k = 0; k < keys; ++k) {
					auto &at = due[on(b * beat)];
					if (b > 0)
						at.push_back(juce::MidiMessage::noteOff(1, 40 + (b - 1) % 5 + 4 * k));
				}
			for (int b = 0; b < beats; ++b)
				for (int k = 0; k < keys; ++k)
					due[on(b * beat)].push_back(juce::MidiMessage::noteOn(1, 40 + b % 5 + 4 * k, uint8_t(100)));
			run(beats * beat + 0.02);
			daw.playing = false;
			run(0.3);
			int wrong = 0;
			double late = 0;
			std::vector<bool> used(steps.size());
			for (int s = 0; s < beats * 4; ++s) {
				const double at = double(on(s * beat / 4)) / 48;
				size_t found = steps.size();
				for (size_t i = 0; i < steps.size() && found == steps.size(); ++i)
					if (!used[i] && steps[i].note == 40 + (s / 4) % 5 + 4 * (s % 4 % keys) && steps[i].at > at && steps[i].at < at + tolerance)
						found = i;
				if (found == steps.size())
					++wrong;
				else
					used[found] = true, late = std::max(late, steps[found].at - at);
			}
			for (const bool u : used)
				wrong += u ? 0 : 1;
			return std::pair(wrong, late);
		};
		for (const int keys : {1, 3})
			for (const double bpm : {97.0, 174.0, 63.0}) {
				int wrong = 0;
				double late = 0;
				for (const double from : {0.0, 16.0, 64.0}) {
					const auto [w, l] = play(bpm, from, 8, keys);
					wrong += w, late = std::max(late, l);
				}
				check(wrong == 0, "SYNC at " + juce::String(bpm, 0) + " BPM from Play on, a chord of " + juce::String(keys) + " a beat: " + juce::String(wrong) + " of 96 steps missing, early, late or too many (the latest " +
				                      juce::String(late, 1) + " ms after the DAW)");
			}
		// Play a little off the bar: a DAW that makes up for the latency starts past it (Logic), GarageBand 8 ms before it
		for (const double past : {11.6, 30.0, -8.0}) {
			int wrong = 0;
			double late = 0;
			for (int k = 0; k < 8; ++k) {
				run(0.0071 * k);
				const auto [w, l] = play(120, 16, 4, 1 + k % 2, past, past > 20 ? 20 : 15); // (the second step catches up)
				wrong += w, late = std::max(late, l);
			}
			// (more than a clock past, its first beat runs up to 9 ms early: a step of a chord that ends then may still come)
			check(wrong <= (past > 20 ? 8 : 0), "Play " + juce::String(std::abs(past), 1) + " ms " + (past > 0 ? "past" : "before") + " a bar line, 8 times: " + juce::String(wrong) + " of 128 steps missing, early, late or too many (the latest " + juce::String(late, 1) + " ms after the DAW)");
		}
		// the DAW stopped: it plays on, at the DAW's tempo
		daw.bpm = 140;
		run(0.6);
		steps.clear();
		due.clear();
		due[count].push_back(juce::MidiMessage::noteOn(1, 48, uint8_t(100)));
		run(1.0);
		const double each = steps.size() > 4 ? (steps.back().at - steps[1].at) / double(steps.size() - 2) : 0; // (the first comes with the key)
		check(std::abs(each - 60000.0 / 140 / 4) < 2.5, "with the DAW stopped the arpeggiator plays at its tempo: a step each " + juce::String(each, 1) + " ms at 140 BPM");
		due[count].push_back(juce::MidiMessage::noteOff(1, 48));
		run(12.0);
		check(p.asleep(), "and it goes to sleep");
		const auto cost = [&](bool playing) { // the share of a core with no note playing
			daw.playing = playing;
			run(1.0);
			const auto from = std::chrono::steady_clock::now();
			run(10.0);
			daw.playing = false;
			return std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count() * 10;
		};
		const double stopped = cost(false), playing = cost(true);
		std::printf("    no note playing: %.1f %% of a core with the DAW stopped, %.1f %% as it plays (the clock keeps it awake)\n", stopped, playing);
		// a session from before it had SYNC
		juce::MemoryBlock state;
		p.getStateInformation(state);
		auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
		juce::XmlElement *sync = nullptr;
		for (auto *e : xml->getChildIterator())
			if (e->getStringAttribute("id") == "sync")
				sync = e;
		check(sync != nullptr, "SYNC is saved");
		xml->removeChildElement(sync, true);
		juce::AudioProcessor::copyXmlToBinary(*xml, state);
		VirusCProcessor old(&rom);
		old.setStateInformation(state.getData(), int(state.getSize()));
		old.prepareToPlay(48000.0, 64);
		check(!old.synced() && old.getLatencySamples() == 0, "a session from before it had SYNC loads with it off, and no latency");
		old.waitForBoot();
		virusc::HardwareView view(old);
		const auto now = juce::Time::getCurrentTime();
		const auto at = view.syncPillForTests();
		view.mouseDown({juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &view, &view, now, at, now, 1, false});
		old.timerCallback(); // (no messages run here)
		check(old.synced() && old.getLatencySamples() == 557, "a click on SYNC turns it on, and the latency with it");
		p.setPlayHead(nullptr);
	}

	std::printf(g_failures ? "%d FAILED\n" : "All passed\n", g_failures);
	return g_failures ? 1 : 0;
}
