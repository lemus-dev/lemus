// Headless checks of a machine's own plugin (ro-mono-303): the host built with one machine
// (LEMUS_MACHINE), as it ships. The machine's own checks run through Lemus (lemustest_instrument,
// lemustest_fx); these check what is different here: the machine is there from the start, and a
// session can't swap it for another.
//   lemustest_<id>                                        run the checks
//   lemustest_<id> --shared                               only the tests that every machine runs (testShared)
//   lemustest_<id> [--shared] --no-skips                  the same, a check left out failing: for a run with every ROM
//   LEMUS_HANG_MS=60000 lemustest_<id>                    a block may take so long (20 s), on a slow machine
//   lemustest_<id> --daws                                 only the DAWs recorded (testRecordings; LEMUS_DAWS=1: each time one comes in)
//   lemustest_<id> --snapshot <png> [about|roms|state|prompt|service] [noroms|noart] [2x]   the plugin's editor, as a PNG
#include "common.h"
#include "host/MidiOut.h"
#include "machines/byte_fifo.h"
#include "host/StandaloneInput.h"
#include "host/WarmFolder.h"

#if JUCE_MAC || JUCE_LINUX
#include <cxxabi.h>
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cfenv>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <limits>
#include <new>
#include <numeric>
#include <thread>

#if LEMUS_PATTERN
#include "pattern.h"
#include "recording.h"
#endif
#include "hands.h"
#if !LEMUS_HANDS
lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &) { return {}; }
#endif

// Every time a thread that is counting takes memory (Rig's calls of processBlock).
namespace {
thread_local bool t_counting = false;
thread_local long t_allocs = 0;
// And every time it gives some back, where a test asks for that (testStartMemory).
thread_local bool t_countFrees = false;
thread_local long t_frees = 0;
// The calls that led to each, one of a kind (nothing here may ask for memory itself).
struct Place {
	void *calls[24];
	int depth;
	long times;
};
constexpr int kMaxPlaces = 400;
thread_local Place t_places[kMaxPlaces];
thread_local int t_placeCount = 0; // (kMaxPlaces: there may have been more)
void notePlace()
{
#if JUCE_MAC || JUCE_LINUX
	Place p{};
	p.depth = backtrace(p.calls, 24);
	p.times = 1;
	for (int i = 0; i < t_placeCount; ++i)
		if (t_places[i].depth == p.depth && std::equal(p.calls + 1, p.calls + p.depth, t_places[i].calls + 1)) {
			++t_places[i].times;
			return;
		}
	if (t_placeCount < kMaxPlaces)
		t_places[t_placeCount++] = p;
#endif
}

[[gnu::noinline]] void countAlloc()
{
	if (!t_counting)
		return;
	t_counting = false;
	++t_allocs;
	notePlace();
	t_counting = true;
}

[[gnu::noinline]] void countFree()
{
	if (!t_counting || !t_countFrees)
		return;
	t_counting = false;
	++t_frees;
	notePlace();
	t_counting = true;
}

// malloc, calloc, realloc and the aligned ones: operator new comes to them, and so do JUCE's HeapBlock (a buffer, a
// MidiBuffer, an Array) and a MidiMessage longer than 8 bytes, which operator new alone doesn't see (seven machines
// took memory for every SysEx a DAW sent them, and passed). On Windows operator new alone is counted.
#if JUCE_MAC
constexpr bool kCountsMalloc = true;
extern "C" {
typedef void(malloc_logger_t)(uint32_t type, uintptr_t, uintptr_t, uintptr_t, uintptr_t result, uint32_t skip);
extern malloc_logger_t *malloc_logger; // libmalloc's own hook: every allocation and free in the process
}
pthread_t s_counted; // a thread_local first touched in the hook would call malloc there
void onMalloc(uint32_t type, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t)
{
	if ((type & 6) != 0 && pthread_equal(pthread_self(), s_counted) != 0)
		(type & 2) != 0 ? countAlloc() : countFree(); // (a realloc is both)
}
#elif defined(__GLIBC__)
constexpr bool kCountsMalloc = true;
#else
constexpr bool kCountsMalloc = false;
#endif

// Once, on the thread that will count (the message thread, which plays the host here).
void countThisThread()
{
#if JUCE_MAC || JUCE_LINUX
	void *calls[4];
	backtrace(calls, 4); // its first call takes memory
#endif
#if JUCE_MAC
	t_counting = false;
	s_counted = pthread_self();
	malloc_logger = &onMalloc;
#endif
}
} // namespace

#if defined(__GLIBC__)
// The program's own stand in front of glibc's.
extern "C" {
void *__libc_malloc(size_t);
void *__libc_calloc(size_t, size_t);
void *__libc_realloc(void *, size_t);
void *__libc_memalign(size_t, size_t);
void __libc_free(void *);
void *malloc(size_t n) noexcept { return countAlloc(), __libc_malloc(n); }
void *calloc(size_t n, size_t each) noexcept { return countAlloc(), __libc_calloc(n, each); }
void *realloc(void *p, size_t n) noexcept { return countAlloc(), __libc_realloc(p, n); }
void *memalign(size_t to, size_t n) noexcept { return countAlloc(), __libc_memalign(to, n); }
void *aligned_alloc(size_t to, size_t n) noexcept { return countAlloc(), __libc_memalign(to, n); }
int posix_memalign(void **p, size_t to, size_t n) noexcept
{
	countAlloc();
	*p = __libc_memalign(to, n);
	return *p != nullptr ? 0 : ENOMEM;
}
void free(void *p) noexcept
{
	if (p != nullptr)
		countFree();
	__libc_free(p);
}
}
#elif !JUCE_MAC
void *operator new(std::size_t n)
{
	countAlloc();
	if (void *p = std::malloc(n > 0 ? n : 1))
		return p;
	throw std::bad_alloc();
}
void *operator new[](std::size_t n) { return operator new(n); }
void operator delete(void *p) noexcept
{
	if (p != nullptr)
		countFree();
	std::free(p);
}
void operator delete[](void *p) noexcept { operator delete(p); }
void operator delete(void *p, std::size_t) noexcept { operator delete(p); }
void operator delete[](void *p, std::size_t) noexcept { operator delete(p); }
#endif

namespace {

using namespace lemus;

const juce::String kId = LEMUS_MACHINE;
const juce::String kNoRoms = "no ROMs for " + kId + " in the private folder";
juce::String s_test; // the one running
void heading(const juce::String &test)
{
	s_test = test;
	std::printf("\n%s\n", test.toRawUTF8());
}
// A note goes in after a new instance's power-on: a machine may mute its outputs at first, as the
// TR-909 does (2.5 s), and its firmware may take a while to boot.
const int kAfterPowerOn = int(3.0 * kRate);

juce::MemoryBlock stateOf(juce::AudioProcessor &p)
{
	juce::MemoryBlock b;
	p.getStateInformation(b);
	return b;
}

// The ROM folder for a check that needs the machine loaded: an empty one, or the private one for a machine that
// doesn't load without its ROMs. False: they aren't there.
bool withRoms(const RomFolder &)
{
	auto missing = [] { return LemusProcessor::anyRequired(LemusProcessor::missingRoms(*findMachine(kId))); };
	if (!missing())
		return true;
	lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms")); // (RomFolder ends it)
	lemus::setRomPromptAnswered(kId, true); // kept in memory: the ROM folder is overridden
	if (!missing())
		return true;
	skip(s_test, kNoRoms);
	return false;
}

void testMachine()
{
	heading(JucePlugin_Name);
	check(machines().size() == 1 && machines().front().id == kId, "it has the " + kId + " alone");

	RomFolder empty;
	const auto *info = findMachine(kId);
	const bool needsRoms = LemusProcessor::anyRequired(LemusProcessor::missingRoms(*info));
	LemusProcessor p;
	check(p.getName() == JucePlugin_Name, juce::String("the host sees it as ") + JucePlugin_Name);
	if (needsRoms) {
		check(p.machine() == nullptr && p.missingMachine() == kId, "without its ROMs it waits for them, as the session's machine");
		std::unique_ptr<LemusEditor> e(dynamic_cast<LemusEditor *>(p.createEditorIfNeeded()));
		check(e != nullptr && e->machineEditor() == nullptr, "and its editor shows the picker with it");
		return;
	}
	check(p.machine() != nullptr && p.machine()->id == kId, "a new instance has the " + kId + " loaded, with no ROM folder");
	check(!p.selectMachine("lemustest-other") && p.machine()->id == kId, "and can't load another machine");
	std::unique_ptr<LemusEditor> e(dynamic_cast<LemusEditor *>(p.createEditorIfNeeded()));
	check(e != nullptr && e->machineEditor() != nullptr, "its editor is the machine's, under the bar: no picker");
	e.reset();

	if (LemusProcessor::kInstrument) {
		juce::AudioBuffer<float> silence(2, int(kAfterPowerOn + kRate));
		silence.clear();
		const auto out = render(p, silence, {{kAfterPowerOn, juce::MidiMessage::noteOn(1, 48, uint8_t(100))},
		                                     {kAfterPowerOn + int(kRate / 2), juce::MidiMessage::noteOff(1, 48)}});
		check(peak(out) > 0.01f, "it plays a note from MIDI");
	} else {
		const auto in = testSignal(int(kRate));
		check(peak(render(p, in)) > 0.01f, "it passes the test signal through its circuit");
	}
}

// The machine's other outputs (MachineInfo::outputs, a drum machine's individual outs): after the
// main one, named, off until the host turns them on. A host may turn them all on, stereo (Onyx
// does), and the machine then plays on the same layout.
void testOutputs()
{
	const auto &outs = findMachine(kId)->outputs;
	if (outs.empty())
		return;
	heading("Outputs");
	RomFolder empty;
	if (!withRoms(empty))
		return;
	LemusProcessor p;
	p.setNonRealtime(true); // a firmware booting on its own thread is waited for
	bool named = p.getBusCount(false) == 1 + int(outs.size());
	for (int i = 0; named && i < int(outs.size()); ++i)
		named = p.getBus(false, 1 + i)->getName() == outs[size_t(i)] && !p.getBus(false, 1 + i)->isEnabled();
	check(named, "its " + juce::String(int(outs.size())) + " other outputs after the main one, named (" + outs.front() + " ...), off");
	auto layout = p.getBusesLayout();
	for (int b = 1; b < layout.outputBuses.size(); ++b)
		layout.outputBuses.getReference(b) = juce::AudioChannelSet::stereo();
	check(p.setBusesLayout(layout) && p.getTotalNumOutputChannels() == 2 * (1 + int(outs.size())), "a host can turn them all on, stereo");
	juce::AudioBuffer<float> silence(p.getTotalNumOutputChannels(), int(kAfterPowerOn + kRate));
	silence.clear();
	const auto out = render(p, silence, {{kAfterPowerOn, juce::MidiMessage::noteOn(1, 48, uint8_t(100))},
	                                     {kAfterPowerOn + int(kRate / 2), juce::MidiMessage::noteOff(1, 48)}});
	const auto own = p.machineProcessor()->getBusesLayout();
	bool all = own.outputBuses.size() == layout.outputBuses.size();
	for (int b = 0; all && b < layout.outputBuses.size(); ++b) // (a mono jack stays one: the shell puts it on both sides)
		all = own.outputBuses[b] == layout.outputBuses[b] || (b > 0 && own.outputBuses[b] == juce::AudioChannelSet::mono());
	check(all && peak(out) > 0.01f, "the machine takes that layout, and plays a note on it");
}

// Every other output on, in stereo and in mono, as hosts open them, in a buffer full of noise (a host's
// isn't cleared): the machine has them all on, and every channel comes back written, a mono jack the
// same on both sides (board #198, #218: a 707 with its outs off in Bitwig, a Drumulator's full of
// whatever was in memory).
void testOutputsWritten()
{
	const auto &outs = findMachine(kId)->outputs;
	if (outs.empty())
		return;
	heading("Outputs, stereo and mono");
	lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	for (const bool stereo : {true, false}) {
		LemusProcessor p;
		if (p.machineProcessor() == nullptr) {
			skip(s_test, kNoRoms);
			break;
		}
		auto layout = p.getBusesLayout();
		for (int b = 1; b < layout.outputBuses.size(); ++b)
			layout.outputBuses.getReference(b) = stereo ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono();
		const bool taken = p.setBusesLayout(layout);
		constexpr int kBlock = 512;
		p.setRateAndBufferSizeDetails(kRate, kBlock);
		p.prepareToPlay(kRate, kBlock);
		int on = 0;
		for (int b = 1; b < p.machineProcessor()->getBusCount(false); ++b)
			on += p.machineProcessor()->getBus(false, b)->isEnabled();
		float most = 0, others = 0;
		bool same = true;
		juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels(), kBlock);
		for (int i = 0; i < int(3 * kRate) / kBlock; ++i) {
			for (int c = 0; c < buf.getNumChannels(); ++c)
				juce::FloatVectorOperations::fill(buf.getWritePointer(c), c < p.getTotalNumInputChannels() ? 0.0f : 1.0e6f, kBlock);
			juce::MidiBuffer midi;
			if (i % 20 == 0)
				midi.addEvent(juce::MidiMessage::noteOn(1, 36 + i / 20, uint8_t(100)), 0);
			p.processBlock(buf, midi);
			most = juce::jmax(most, buf.getMagnitude(0, kBlock));
			for (int c = p.getMainBusNumOutputChannels(); c < buf.getNumChannels(); ++c)
				others = juce::jmax(others, buf.getMagnitude(c, 0, kBlock));
			for (int b = 1; stereo && b < p.getBusCount(false); ++b) {
				const int at = p.getChannelIndexInProcessBlockBuffer(false, b, 0);
				same = same && (p.machineProcessor()->getBus(false, b)->getNumberOfChannels() == 2 || std::equal(buf.getReadPointer(at), buf.getReadPointer(at) + kBlock, buf.getReadPointer(at + 1)));
			}
		}
		p.releaseResources();
		check(taken && on == int(outs.size()) && most < 100.0f && same,
		      juce::String(stereo ? "in stereo" : "in mono") + ": " + juce::String(on) + " of " + juce::String(int(outs.size())) + " on in the machine, every channel written (peak " + juce::String(most, 3) + ", the other outs' " + juce::String(others, 3) + ")");
	}
	lemus::romfolder::setOverride({});
}

void testSessions()
{
	heading("Sessions");
	RomFolder empty;
	if (!withRoms(empty))
		return;
	// a firmware that boots on a thread of its own is waited for: its state is whole from then on
	auto boot = [](LemusProcessor &p) {
		juce::AudioBuffer<float> silence(std::max(p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), kBlock);
		silence.clear();
		p.setNonRealtime(true);
		render(p, silence);
	};
	LemusProcessor a;
	boot(a);
	auto &knob = a.slot(0);
	const auto &params = a.machineProcessor()->getParameters();
	const bool toggles = !params.isEmpty() && params[0]->isBoolean(); // (a switch comes back at an end of its travel)
	knob.setValueNotifyingHost(knob.getValue() < 0.5f ? (toggles ? 1.0f : 0.8f) : toggles ? 0.0f : 0.2f);
	const float set = params.isEmpty() ? 0.0f : knob.getValue();
	const auto saved = stateOf(a);
	const auto tree = juce::ValueTree::readFromData(saved.getData(), saved.getSize());
	check(tree.hasType("LEMUS") && tree["machine"].toString() == kId, "a session saves the machine as Lemus does, so either opens it");

	LemusProcessor b;
	b.setStateInformation(saved.getData(), int(saved.getSize()));
	check(b.machine() != nullptr && b.machine()->id == kId && b.slot(0).getValue() == set, "a saved session loads back, its settings with it");

	juce::ValueTree other("LEMUS");
	other.setProperty("version", 1, nullptr);
	other.setProperty("machine", "lemustest-other", nullptr);
	other.setProperty("state", juce::var(juce::MemoryBlock("x", 1)), nullptr);
	juce::MemoryOutputStream out;
	other.writeToStream(out);
	b.setStateInformation(out.getData(), int(out.getDataSize()));
	check(b.machine() != nullptr && b.machine()->id == kId && b.slot(0).getValue() == set, "another machine's session leaves it as it was");

	// The bar's State pop-up: the same bytes in a file, which the standalone app's Options menu
	// saves and loads too.
	juce::TemporaryFile file;
	check(a.saveStateTo(file.getFile()).isEmpty() && file.getFile().loadFileAsString().length() > 0, "it saves its state to a file");
	juce::MemoryBlock written;
	file.getFile().loadFileAsData(written);
	check(written == saved, "the session's bytes, as the standalone app saves them");
	LemusProcessor c;
	check(c.loadStateFrom(file.getFile()).isEmpty() && c.slot(0).getValue() == set, "and a new instance loads the file, its settings with it");
	juce::TemporaryFile otherFile;
	otherFile.getFile().replaceWithData(out.getData(), out.getDataSize());
	const auto otherError = c.loadStateFrom(otherFile.getFile());
	check(otherError.contains("lemustest-other") && c.machine()->id == kId && c.slot(0).getValue() == set,
	      "another machine's file is refused (\"" + otherError + "\"), leaving it as it was");
	juce::TemporaryFile junk;
	junk.getFile().replaceWithText("not a state");
	check(c.loadStateFrom(junk.getFile()).isNotEmpty() && c.slot(0).getValue() == set, "and so is a file that isn't a state");

	// The State pop-up's Reset: the machine as a new instance starts.
	LemusProcessor fresh, another;
	bool same = c.resetMachine() && c.machine()->id == kId;
	for (auto *p : {&c, &fresh, &another})
		boot(*p);
	for (int i = 0; i < c.machineProcessor()->getParameters().size(); ++i)
		same = same && c.slot(i).getValue() == fresh.slot(i).getValue();
	// (byte for byte, unless no two are: a unit's RAM comes up with anything in it, or it has a hiss of its own)
	check(same && (stateOf(c) == stateOf(fresh) || stateOf(fresh) != stateOf(another)), "Reset makes it a new instance: the same machine, its state as a new one's");
}

// The ROM prompt's words (host/LemusEditor.cpp), in one pattern on every machine: for each optional
// image, what it holds and where ("The sequencer program, in the CPU's 2 KB mask ROM (IC8). Roland's
// copyrighted work, not included: Lemus uses your own dump."; the chip as the unit's board names it, and
// "your own copy" of a file the maker published), then what the machine keeps and loses without it, each
// line "Label: fact" ("Sound: the same as with the ROM", "Sync: none").
void testRomTexts()
{
	heading("The ROM prompt's words");
	for (const auto &r : findMachine(kId)->roms) {
		if (!r.optional)
			continue;
		if (r.extra) { // no prompt and no mode (RomSpec::extra): what it is and what the machine does without it
			check(r.what.isNotEmpty() && r.without.isNotEmpty() && r.mode.isEmpty(), r.name + ": an extra: what it is and what the machine does without it");
			continue;
		}
		check(r.what.isNotEmpty() && r.mode.isNotEmpty() && r.without.isNotEmpty(), r.name + ": its name, its mode and what it lacks, for the bar");
		check((r.about.contains("(IC") || r.about.contains("(U"))
		          && (r.about.endsWith(" not included: Lemus uses your own dump.") || r.about.endsWith(" not included: Lemus uses your own copy.")),
		      r.name + ": what it holds and where (\"" + r.about + "\")");
		bool lines = !r.modeHas.isEmpty() && !r.modeLacks.isEmpty();
		for (const auto &l : r.modeHas)
			lines = lines && l.indexOf(": ") > 0;
		for (const auto &l : r.modeLacks)
			lines = lines && l.indexOf(": ") > 0;
		check(lines, r.name + ": what the machine keeps and loses without it, each a \"Label: fact\" line");
	}
}

juce::CallOutBox *findCallOut(juce::Component &c)
{
	if (auto *box = dynamic_cast<juce::CallOutBox *>(&c))
		return box;
	for (auto *child : c.getChildren())
		if (auto *box = findCallOut(*child))
			return box;
	return nullptr;
}

// Logic and GarageBand send an instrument about 420 bytes of tuning SysEx at every Play (a master
// fine tuning and a MIDI tuning dump, universal real time). A firmware fed host MIDI through a UART
// at MIDI speed takes 0.32 ms a byte, so unless SysEx not for the machine is dropped first the
// first notes come about 130 ms late (RULES.md; the TR-909's forum t/67, ob-poly-1000 before
// release). Two fresh instances from the private ROM folder, rendered offline: a note alone, and the
// same note just after such a dump; the note may not move by 5 ms.
void testSysExAtPlay()
{
	if (!LemusProcessor::kInstrument)
		return; // an effect has no note to time
	heading("A host's SysEx at Play");
	lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	lemus::setRomPromptAnswered(kId, true); // kept in memory: the ROM folder is overridden
	auto onset = [](bool sysex, int channel) {
		LemusProcessor p;
		if (p.machine() == nullptr)
			return -2;
		p.setNonRealtime(true); // as a bounce: a firmware booting on its own thread is waited for
		MidiEvents ev;
		if (sysex) {
			std::vector<uint8_t> dump(418, 0x10);
			dump[0] = 0x7f, dump[1] = 0x7f, dump[2] = 0x08; // all devices, MIDI tuning standard
			ev.push_back({kAfterPowerOn, juce::MidiMessage::createSysExMessage(dump.data(), int(dump.size()))});
		}
		ev.push_back({kAfterPowerOn, juce::MidiMessage::noteOn(channel, 48, uint8_t(100))});
		ev.push_back({kAfterPowerOn + int(kRate / 2), juce::MidiMessage::noteOff(channel, 48)});
		juce::AudioBuffer<float> silence(2, int(kAfterPowerOn + kRate));
		silence.clear();
		const auto out = render(p, silence, ev);
		float top = 0;
		for (int c = 0; c < out.getNumChannels(); ++c)
			top = std::max(top, out.getMagnitude(c, kAfterPowerOn, out.getNumSamples() - kAfterPowerOn));
		if (top < 0.01f)
			return -1;
		for (int i = kAfterPowerOn; i < out.getNumSamples(); ++i)
			for (int c = 0; c < out.getNumChannels(); ++c)
				if (std::fabs(out.getSample(c, i)) > 0.1f * top)
					return i - kAfterPowerOn;
		return -1;
	};
	// channel 1, or 10 for a machine that listens there only as it ships (the TR-707: OMNI off)
	int channel = 1;
	int plain = onset(false, channel);
	if (plain == -2) {
		skip(s_test, kNoRoms);
		return;
	}
	if (plain == -1) {
		channel = 10;
		plain = onset(false, channel);
	}
	const int after = onset(true, channel);
	const auto ms = [](int n) { return n < 0 ? juce::String("none") : juce::String(n * 1000.0 / kRate, 1) + " ms"; };
	check(plain >= 0 && after >= 0 && std::abs(after - plain) < int(0.005 * kRate),
	      "a 420-byte tuning SysEx just before a note doesn't delay it (note 48, channel " + juce::String(channel) + ": " + ms(plain) +
	          ", after the SysEx " + ms(after) + ")");
}

// Some hosts call a plugin only while they play, or not while it's silent (al-fx-quad2's panel was dead in
// Reaper until Play). With its window open the machine then runs in the plugin itself (LemusProcessor::runIdle), so the panel still works; with
// the window closed, in an offline render, or while the host calls, it doesn't.
void testHostStopped()
{
	heading("The host stops calling");
	lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	LemusProcessor p;
	if (p.machine() == nullptr) {
		skip(s_test, kNoRoms);
		return;
	}
	p.setRateAndBufferSizeDetails(kRate, 512);
	p.prepareToPlay(kRate, 512);
	pump(1300);
	check(!p.idling(), "with the window closed the machine doesn't run");
	// (seven machines wait for the audio thread to hand over their memory, for 400 ms at most: counted in sleeps
	// of 1 ms that was 6 s on Windows, where a sleep takes 16 ms while the host's window is hidden)
	juce::AudioBuffer<float> buf(juce::jmax(p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), 512);
	juce::MidiBuffer midi;
	int took = 10000;
	for (int k = 0; k < 3 && took >= 650; ++k) { // (the best of three: a busy computer)
		buf.clear();
		p.setNonRealtime(true); // past its firmware's start
		p.processBlock(buf, midi); // (one asks only a host that has just called)
		p.setNonRealtime(false);
		const auto asked = juce::Time::getMillisecondCounter();
		stateOf(p);
		took = std::min(took, int(juce::Time::getMillisecondCounter() - asked));
	}
	check(took < 650, "the host saves its session then: it doesn't wait long (" + juce::String(took) + " ms)");
	std::unique_ptr<LemusEditor> e(dynamic_cast<LemusEditor *>(p.createEditorIfNeeded()));
	pump(1300);
	check(p.idling(), "with the window open it runs without the host");
	bool ran = false;
	for (int i = 0; i < 50; ++i) {
		buf.clear();
		midi.clear();
		p.processBlock(buf, midi);
		pump(10);
		ran = ran || (i > 10 && p.idling());
	}
	check(!ran, "the host calls again: only the host runs it");
	p.setNonRealtime(true);
	pump(1500);
	check(!p.idling(), "a gap in an offline render isn't filled");
	p.setNonRealtime(false);
	pump(300);
	check(p.idling(), "back in real time, it is");
	p.releaseResources();
	pump(300);
	check(p.idling(), "and after the host releases it");
	e.reset();
	check(!p.idling(), "the window closes: it stops");
}

// The host closes the window with a call-out open (About, State, ROMs or Artwork) the way JUCE's AU wrapper
// does: its holder deletes every component still in it, the editor and anything else. A call-out
// launched into that window with launchAsynchronously is a member of its callback, not a heap object
// of its own, and deleting it aborted Logic's plugin process (a user's crash reports, al-fx-quadgt 0.1.2).
void testCloseWithCallOut()
{
	heading("The window closes with a call-out open");
	lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	lemus::setRomPromptAnswered(kId, true); // kept in memory: the ROM folder is overridden
	LemusProcessor p;
	if (p.machine() == nullptr) {
		skip(s_test, kNoRoms);
		return;
	}
	for (const juce::String pill : {"About", "State", "ROMs"}) {
		juce::Component window; // the wrapper's holder (JuceAU::EditorCompHolder)
		auto *e = p.createEditorIfNeeded();
		window.setSize(e->getWidth(), e->getHeight());
		window.addAndMakeVisible(e);
		auto *b = findButton(*e, pill);
		if (b == nullptr && pill == "ROMs")
			b = findButton(*e, "Add "); // the ROMs pill while a ROM is missing
		if (b == nullptr && pill == "ROMs")
			b = findButton(*e, "Artwork"); // the same pill on a machine that takes no ROM
		if (b == nullptr) {
			check(false, pill + ": the bar has the pill");
			continue;
		}
		b->triggerClick();
		pump(50);
		check(findCallOut(window) != nullptr, pill + ": its call-out is open");
		p.editorBeingDeleted(e);
		window.deleteAllChildren();
		pump(300);
		check(findCallOut(window) == nullptr && juce::ModalComponentManager::getInstance()->getNumModalComponents() == 0,
		      pill + ": the window closes with it open, and nothing is left modal");
	}
	std::unique_ptr<LemusEditor> e(dynamic_cast<LemusEditor *>(p.createEditorIfNeeded()));
	check(e != nullptr && e->machineEditor() != nullptr && dynamic_cast<juce::GenericAudioProcessorEditor *>(e->machineEditor()) == nullptr,
	      "and the window opens again with the machine's own editor");
}

// ---- Tests that every machine runs, so a bug fixed in one can't come back in another (RULES.md).

// What the instrument plays by itself (machine.cmake, lemus_plugin SEQUENCER): none, own or sync.
const juce::String kSequencer = LEMUS_SEQUENCER;
const bool kSync = kSequencer == "sync"; // it has the bar's SYNC

// A call of processBlock that never returns ends the program as a failure: nothing can stop the call.
struct Watchdog {
	std::atomic<int64_t> since{0}; // when the call began (ms), 0 between calls
	std::atomic<bool> stop{false};
	const int64_t limit = std::getenv("LEMUS_HANG_MS") != nullptr ? std::atoll(std::getenv("LEMUS_HANG_MS")) : 20000;
	juce::String doing;
	std::thread thread{[this] {
		while (!stop) {
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
			const auto t = since.load();
			if (t != 0 && now() - t > limit) {
				std::printf("FAIL  a block never came back: %s\n\nStopped here: the machine hangs.\n", doing.toRawUTF8());
				std::fflush(stdout);
				std::_Exit(1);
			}
		}
	}};
	static int64_t now() { return int64_t(juce::Time::getMillisecondCounterHiRes()) + 1; }
	~Watchdog()
	{
		stop = true;
		thread.join();
	}
};

// A DAW with the plugin in it, from the private ROM folder.
struct Rig {
	struct Head final : juce::AudioPlayHead {
		bool playing = false, looping = false, tellLoop = true, tellPlace = true, tellTempo = true;
		juce::Optional<int64_t> samples; // where it is in samples, if it tells
		double ppq = 0, bpm = 120, loopStart = 0, loopEnd = 4;
		TimeSignature bar{4, 4};
		juce::Optional<double> barLine; // where one is, if it tells
		juce::Optional<PositionInfo> given; // or all of it, as recorded
		juce::Optional<PositionInfo> getPosition() const override
		{
			if (given)
				return given;
			PositionInfo i;
			i.setIsPlaying(playing);
			if (tellPlace)
				i.setPpqPosition(ppq);
			if (tellTempo)
				i.setBpm(bpm);
			i.setTimeInSamples(samples);
			i.setTimeSignature(bar);
			i.setPpqPositionOfLastBarStart(barLine);
			if (looping && tellLoop) {
				i.setIsLooping(true);
				i.setLoopPoints(LoopPoints{loopStart, loopEnd});
			}
			return i;
		}
	};
	Head head;
	LemusProcessor p;
	juce::AudioBuffer<float> buffer;
	juce::MidiBuffer midi;
	int block;
	long allocs = 0;
	int sent = 0; // the events that came out at the unit's MIDI OUT
	bool finite = true;
	static inline Watchdog *s_dog = nullptr;

	explicit Rig(int blockSize = 128, bool sideChain = false) : block(blockSize)
	{
		if (p.machine() == nullptr)
			return;
		if (sideChain && p.getBusCount(true) > 0)
			p.getBus(true, 0)->enable(true);
		p.setPlayHead(&head);
		p.setNonRealtime(true); // a firmware booting on its own thread is waited for
		p.setRateAndBufferSizeDetails(kRate, block);
		p.prepareToPlay(kRate, block);
		buffer.setSize(std::max({2, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()}), block);
		midi.ensureSize(1 << 17); // the DAW's own buffer: its growth isn't the plugin's
	}
	~Rig() { p.setPlayHead(nullptr); }
	bool ok() const { return p.machine() != nullptr; }

	// Every other output on, in stereo, as Onyx opens them.
	void allOutputs()
	{
		auto layout = p.getBusesLayout();
		for (int b = 1; b < layout.outputBuses.size(); ++b)
			layout.outputBuses.getReference(b) = juce::AudioChannelSet::stereo();
		p.setBusesLayout(layout);
		p.prepareToPlay(kRate, block);
		buffer.setSize(std::max(p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), block);
	}
	// Whether both sides of every output that is a mono jack are the same (a block's, in `buffer`).
	bool jacksSame()
	{
		bool same = true;
		for (int b = 1; b < p.getBusCount(false); ++b) {
			const auto *l = buffer.getReadPointer(p.getChannelIndexInProcessBlockBuffer(false, b, 0));
			same = same && (p.machineProcessor()->getBus(false, b)->getNumberOfChannels() == 2 || std::equal(l, l + block, buffer.getReadPointer(p.getChannelIndexInProcessBlockBuffer(false, b, 1))));
		}
		return same;
	}

	juce::RangedAudioParameter *param(const char *id)
	{
		for (auto *q : p.machineProcessor()->getParameters())
			if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q); r != nullptr && r->getParameterID() == id)
				return r;
		return nullptr;
	}
	void sync(bool on)
	{
		if (auto *s = param("sync"))
			s->setValueNotifyingHost(on ? 1.0f : 0.0f);
	}

	// Runs for `seconds`; `fill` puts in each block's MIDI and input (its first sample's place).
	// Returns the main output's left side.
	std::function<void()> heard; // after each block: its sound is in `buffer`
	std::vector<float> run(double seconds, const std::function<void(int)> &fill = {})
	{
		const int total = juce::roundToInt(seconds * kRate);
		std::vector<float> out;
		out.reserve(size_t(total + block));
		for (int at = 0; at < total; at += block) {
			buffer.clear();
			midi.clear();
			if (fill)
				fill(at);
			if (s_dog != nullptr)
				s_dog->since = Watchdog::now();
			t_allocs = 0;
			t_counting = true;
			p.processBlock(buffer, midi);
			t_counting = false;
			if (s_dog != nullptr)
				s_dog->since = 0;
			allocs += t_allocs;
			sent += LEMUS_MIDI_OUT ? midi.getNumEvents() : 0;
			for (int c = 0; c < p.getTotalNumOutputChannels(); ++c)
				for (int i = 0; i < block; ++i)
					finite = finite && std::isfinite(buffer.getSample(c, i));
			out.insert(out.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + block);
			if (heard)
				heard();
			if (head.playing) {
				head.ppq += block / kRate * head.bpm / 60.0;
				if (head.looping && head.ppq >= head.loopEnd - 1e-9)
					head.ppq -= head.loopEnd - head.loopStart;
			}
		}
		return out;
	}
	long takeAllocs() { return std::exchange(allocs, 0); }
	void add(int at, int when, const juce::MidiMessage &m)
	{
		if (when >= at && when < at + block)
			midi.addEvent(m, when - at);
	}
	// What the machine is for: a note, or the test signal through an effect. Its peak.
	float playSomething(int channel)
	{
		float top = 0;
		if (LemusProcessor::kInstrument) {
			for (const float v : run(1.0, [&](int at) {
				     add(at, 0, juce::MidiMessage::noteOn(channel, 48, uint8_t(100)));
				     add(at, int(kRate / 2), juce::MidiMessage::noteOff(channel, 48));
			     }))
				top = std::max(top, std::abs(v));
			return top;
		}
		const auto in = testSignal(int(kRate) + block);
		for (const float v : run(1.0, [&](int at) {
			     for (int c = 0; c < std::min(2, p.getTotalNumInputChannels()); ++c)
				     buffer.copyFrom(c, 0, in, c, at, block);
		     }))
			top = std::max(top, std::abs(v));
		return top;
	}
	// The channel it plays on as it ships: 1, or 10 (the TR-707).
	int channel = 1;
	void settle()
	{
		run(4.0); // past its power-on and its firmware's boot
		if (LemusProcessor::kInstrument && playSomething(1) < 0.003f)
			channel = 10;
		run(1.0);
		takeAllocs();
		t_placeCount = 0;
	}
};

// The time a hand takes on the unit (tests/hands.h).
Run passing(Rig &r)
{
	return [&r](double seconds, const juce::MidiBuffer &midi) {
		r.run(seconds, [&](int at) {
			if (at == 0)
				r.midi.addEvents(midi, 0, -1, 0);
		});
	};
}

// Where memory was taken: each place's calls, from the one that asked, and how often.
void printPlaces()
{
#if JUCE_MAC || JUCE_LINUX
	juce::StringArray places;
	std::vector<long> times;
	for (int i = 0; i < t_placeCount; ++i) {
		juce::StringArray calls;
		for (int k = 2; k < t_places[i].depth && calls.size() < 4; ++k) {
			Dl_info info{};
			if (dladdr(t_places[i].calls[k], &info) == 0 || info.dli_sname == nullptr)
				continue;
			int status = 0;
			char *name = abi::__cxa_demangle(info.dli_sname, nullptr, nullptr, &status);
			const juce::String s(name != nullptr ? name : info.dli_sname);
			std::free(name);
			if (s.contains("LemusProcessor"))
				break;
			if (!s.startsWith("operator new") && !s.contains("std::"))
				calls.add(s.upToFirstOccurrenceOf("(", false, false));
		}
		const auto place = calls.joinIntoString(" <- ");
		if (const int at = places.indexOf(place); at >= 0) {
			times[size_t(at)] += t_places[i].times;
		} else {
			places.add(place);
			times.push_back(t_places[i].times);
		}
	}
	for (int i = 0; i < places.size(); ++i)
		std::printf("      %ld times: %s\n", times[size_t(i)], places[i].toRawUTF8());
#endif
	t_placeCount = 0;
}

// Whether all of it was a DSP emulator compiling the chip's code as it first runs (the Virus C's).
bool allCompiling()
{
	bool all = t_placeCount > 0 && t_placeCount < kMaxPlaces;
#if JUCE_MAC || JUCE_LINUX
	for (int i = 0; i < t_placeCount; ++i) {
		bool compiling = false;
		for (int k = 2; k < t_places[i].depth && !compiling; ++k) {
			Dl_info info{};
			compiling = dladdr(t_places[i].calls[k], &info) != 0 && info.dli_sname != nullptr && std::strstr(info.dli_sname, "dsp56k") != nullptr
			            && std::strstr(info.dli_sname, "Jit") != nullptr;
		}
		all = all && compiling;
	}
#endif
	return all;
}

// Whether that can't be told: with no dladdr (Windows) nothing says what the memory was for, and a machine that
// compiles its DSP's code may have taken all of it for that. Said and named in the last line, with --no-skips too:
// the ROMs don't help. Any other machine is judged.
bool cantTell(const Hands &hands, const juce::String &what, long times)
{
#if JUCE_MAC || JUCE_LINUX
	juce::ignoreUnused(hands, what, times);
	return false;
#else
	if (!hands.compiles || times == 0)
		return false;
	std::printf("      %s: taken %ld times, whether to compile the DSP's code can't be told on this system\n", what.toRawUTF8(), times);
	g_skipped.add(s_test + " (" + what + ")");
	return true;
#endif
}

bool noRoms(const Rig &r)
{
	if (r.ok())
		return false;
	skip(s_test, kNoRoms);
	return true;
}

// What the machine says of itself in machine.cmake, which the tests below go by.
void testDeclared()
{
	heading("What machine.cmake says");
	if (LemusProcessor::kInstrument)
		check(kSequencer.isNotEmpty(), "lemus_plugin's SEQUENCER says what it plays by itself (none, own or sync)");
	Rig r;
	if (noRoms(r))
		return;
	auto *s = r.param("sync");
	const bool has = dynamic_cast<juce::AudioParameterBool *>(s) != nullptr;
	if (LemusProcessor::kInstrument) // (an effect's SYNC only sets its delays' tempo: host/TempoClock.h)
		check(has == kSync, has ? "it has SYNC, so SEQUENCER is sync" : "it has no SYNC, so SEQUENCER isn't sync");
	// Bitwig ("Trust plugin", its default) and Cubase stop calling a plugin once its tail has passed with no
	// notes in, except on the selected track, and its sequencer or arpeggiator stops for good (ro-mono-303, a
	// user in Bitwig; ro-drums-606)
	if (kSequencer.isNotEmpty() && kSequencer != "none")
		check(std::isinf(r.p.getTailLengthSeconds()), "it plays by itself, so its tail is endless (" + juce::String(r.p.getTailLengthSeconds()) + " s)");
}

// The machine's other outputs carry sound: notes come out of one of them, once a cable or an assignment sends a
// voice there (tests/hands.h), and out of both sides of a mono jack. (testOutputsWritten ran with nothing in
// the jacks of ro-drums-707, em-drums-12 and ya-drums-30, silent on both sides whatever became of them.)
void testOutputSounds()
{
	const auto &outs = findMachine(kId)->outputs;
	if (outs.empty())
		return;
	heading("Sound on another output");
	Rig r;
	if (noRoms(r))
		return;
	r.allOutputs();
	r.settle();
	const auto hands = handsOn(*r.p.machineProcessor());
	int on = hands.cable ? hands.cable(passing(r)) : 0;
	std::vector<float> tops(outs.size() + 1, 0.0f);
	bool same = true;
	r.heard = [&] {
		same = same && r.jacksSame();
		for (int b = 1; b < int(tops.size()); ++b)
			tops[size_t(b)] = std::max(tops[size_t(b)], r.buffer.getMagnitude(r.p.getChannelIndexInProcessBlockBuffer(false, b, 0), 0, r.block));
	};
	r.run(4.0, [&](int at) {
		for (int k = 0; k < 25; ++k) {
			r.add(at, k * 7200, juce::MidiMessage::noteOn(r.channel, 36 + k, uint8_t(110)));
			r.add(at, k * 7200 + 4800, juce::MidiMessage::noteOff(r.channel, 36 + k));
		}
	});
	if (on == 0)
		on = int(std::max_element(tops.begin(), tops.end()) - tops.begin());
	check(tops[size_t(on)] > 0.01f && same, (on > 0 ? outs[size_t(on - 1)] : juce::String("one of them")) + " plays notes (peak " + juce::String(tops[size_t(on)], 3) + ")" +
	                                            (same ? "" : ", but not the same on both sides"));
}

// State -> Reset, or its ROMs changed, while the host plays with the other outputs open in stereo: until the new
// machine is in, the one playing keeps its own layout, each mono jack on both sides (the shell set the new one's
// on it, and one jack's sound came out on one side with the next jack's on the other).
void testSwapWhilePlaying()
{
	Rig r(64);
	if (!r.ok() || findMachine(kId)->outputs.empty())
		return;
	r.allOutputs();
	if (r.p.machineProcessor()->getBus(false, 1)->getNumberOfChannels() == 2)
		return; // its outputs are stereo, or it takes them so
	heading("Reset while it plays");
	r.settle();
	if (const auto hands = handsOn(*r.p.machineProcessor()); hands.cable)
		hands.cable(passing(r));
	const auto session = stateOf(r.p);
	std::atomic<bool> stop{false};
	std::atomic<int> heard{0}, wrong{0};
	std::atomic<int64_t> played{0};
	// the host's thread: blocks of one sample, so one of them falls into the swap
	std::thread host([&] {
		juce::AudioBuffer<float> b(r.buffer.getNumChannels(), 1);
		juce::MidiBuffer midi;
		for (int64_t at = 0; !stop; ++at) {
			b.clear();
			midi.clear();
			if (at % 4800 == 0)
				midi.addEvent(juce::MidiMessage::noteOn(r.channel, 36 + int(at / 4800 % 25), uint8_t(110)), 0);
			if (at % 4800 == 2400)
				midi.addEvent(juce::MidiMessage::noteOff(r.channel, 36 + int(at / 4800 % 25)), 0);
			r.p.processBlock(b, midi);
			++played;
			for (int bus = 1; bus < r.p.getBusCount(false); ++bus) {
				const int c = r.p.getChannelIndexInProcessBlockBuffer(false, bus, 0);
				wrong += b.getSample(c, 0) != b.getSample(c + 1, 0) ? 1 : 0;
				heard += std::abs(b.getSample(c, 0)) > 0.01f ? 1 : 0;
			}
		}
	});
	auto plays = [&heard, &played] { // the one that is in, heard on a jack within 5 s of its own time
		const int was = heard;
		const int64_t from = played;
		for (const auto began = Watchdog::now(); played - from < int64_t(5 * kRate) && heard - was < 100 && Watchdog::now() - began < 60000;)
			juce::Thread::sleep(10);
		return heard - was >= 100;
	};
	int resets = 0, worked = 0, after = 0;
	plays();
	for (const auto began = Watchdog::now(); resets < 40 && Watchdog::now() - began < 20000; ++resets) {
		const auto *was = r.p.machineProcessor();
		worked += r.p.resetMachine() && r.p.machineProcessor() != was ? 1 : 0;
		r.p.setStateInformation(session.getData(), int(session.getSize()));
		after += plays() ? 1 : 0;
	}
	stop = true;
	host.join();
	check(resets > 0 && worked == resets && after == resets, juce::String(worked) + " of " + juce::String(resets) + " resets put a new one in, heard after " + juce::String(after));
	check(wrong == 0 && heard > 0, juce::String(resets) + " resets: both sides of every mono jack stay the same (" + juce::String(wrong.load()) + " samples differ, " + juce::String(heard.load()) + " heard)");
}

// A DAW that plays without telling its place in quarter notes: the shell counts one, block by block, whether or not
// the machine asks for it, and tells the tempo it counts with.
void testPlace()
{
	Rig r(480); // 0.02 of a quarter note at 120
	if (noRoms(r))
		return;
	heading("A DAW that doesn't tell its place");
	const auto play = [&](bool bypassed = false) {
		r.buffer.clear();
		r.midi.clear();
		bypassed ? r.p.processBlockBypassed(r.buffer, r.midi) : r.p.processBlock(r.buffer, r.midi);
	};
	const auto told = [&] { return *r.p.machineProcessor()->getPlayHead()->getPosition(); };
	const auto place = [&] {
		play();
		return told().getPpqPosition().orFallback(-1.0);
	};
	const auto say = [](std::initializer_list<double> places) {
		juce::StringArray s;
		for (const double x : places)
			s.add(juce::String(x, 3));
		return " (" + s.joinIntoString(", ") + ")";
	};
	const auto is = [](double a, double b) { return std::abs(a - b) < 1e-6; };
	auto &h = r.head;
	h.tellPlace = false;
	h.playing = true;
	{
		const double a = place(), b = place();
		play(true); // (nobody asks)
		const double c = place();
		check(is(a, 0) && is(b, 0.02) && is(c, 0.06), "counted on from Play, through a bypassed block too" + say({a, b, c}));
		h.playing = false;
		play(true);
		h.playing = true;
		const double d = place();
		place();
		r.p.prepareToPlay(kRate, r.block);
		const double e = place();
		check(is(d, 0) && is(e, 0), "from 0 again after a Stop while bypassed, and prepared again" + say({d, e}));
	}
	{
		h.tellPlace = h.looping = true;
		h.loopStart = 4;
		h.loopEnd = 8;
		h.ppq = 7.99;
		play();
		h.tellPlace = false;
		const double a = place(), b = place();
		h.looping = false;
		check(is(a, 4.01) && is(b, 4.03), "round a loop it tells the points of" + say({a, b}));
		h.tellPlace = h.looping = true;
		h.ppq = 7.99;
		h.samples = 300000; // (the tempo changed on the way: they say nothing of the quarter notes)
		play();
		h.tellPlace = false;
		h.samples = 100000;
		const double c = place();
		h.samples = {};
		h.looping = false;
		check(is(c, 4.01), "and where its sample position goes back with it" + say({c}));
	}
	{
		h.playing = false;
		play();
		h.playing = true;
		h.samples = 48000; // (2 at 120)
		const double a = place();
		h.samples = 48480;
		const double b = place();
		h.samples = 72000;
		const double c = place(), d = place();
		h.samples = 72960; // (480 on from the second of the two, 960 from the first)
		h.bpm = 60;
		const double e = place();
		h.bpm = 120;
		h.samples = {};
		check(is(e, 3.04), "a block told in two parts with one sample position is no jump" + say({e}));
		check(is(a, 2) && is(b, 2.02) && is(c, 3) && is(d, 3.02), "where its sample position says, at Play and where that jumps; one that stands still is counted on" + say({a, b, c, d}));
	}
	{
		h.tellTempo = false;
		const double a = place(), b = place(), bpm = told().getBpm().orFallback(0.0);
		h.tellTempo = true;
		check(is(b - a, 0.02) && is(bpm, 120), "without a tempo either: 120, and the machine is told it (" + juce::String(bpm) + ")");
	}
	{ // it stops calling, and the machine runs in its window meanwhile
		r.p.setNonRealtime(false);
		std::unique_ptr<juce::AudioProcessorEditor> e(r.p.createEditorIfNeeded());
		pump(1500);
		const bool ran = r.p.idling();
		e.reset();
		const double a = place();
		check(ran && is(a, 0), "from 0 again after it stopped calling" + say({a}));
	}
}

// A session saved while the host plays: the audio thread waits for whoever holds the machine's lock, so a save has
// it for the copying alone. (The TR-909 made its Base64 text under it.)
void testSaveLock()
{
	Rig r;
	if (noRoms(r))
		return;
	heading("The lock while a session is saved");
	r.settle();
	auto &lock = r.p.machineProcessor()->getCallbackLock();
	std::atomic<bool> stop{false};
	std::atomic<int64_t> tries{0}, waits{0};
	std::thread audio([&] {
		for (; !stop; ++tries) {
			if (const juce::ScopedTryLock got(lock); !got.isLocked())
				++waits;
			for (volatile int k = 0; k < 200;) // the lock mostly free, so the save gets it
				k = k + 1;
		}
	});
	juce::MemoryBlock state;
	while (tries == 0)
		juce::Thread::yield();
	const int64_t from = tries, held = waits;
	const auto began = Watchdog::now();
	while (Watchdog::now() - began < 500 || (tries - from < 10000 && Watchdog::now() - began < 10000)) // (a busy computer)
		r.p.machineProcessor()->getStateInformation(state);
	const int64_t tried = tries - from;
	const double share = double(waits - held) / double(std::max<int64_t>(1, tried));
	stop = true;
	audio.join();
	check(tried >= 1000 && share < 0.5, "a save holds up the audio thread for " + juce::String(100.0 * share, 1) + " % of its time");
}

// A session saved while the DAW holds a note and the pedal opens with both let go: the keys and the pedal that held
// them are up, and nothing else will tell the unit (ko-digital-1 sounded on for good: card #273, a user's project).
// The measure is the same session with the DAW's note-off and pedal-up sent as it opens, so a sound that dies away on
// its own, a release tail and a hiss count the same in both.
void testHeldSession()
{
	if (!LemusProcessor::kInstrument)
		return;
	Rig a;
	if (noRoms(a))
		return;
	heading("A session saved while a note is held");
	a.settle();
	const int ch = a.channel, note = 60;
	auto dB = [](const std::vector<float> &out, double seconds) { // the end's level, in dBFS
		double sum = 0;
		const size_t n = size_t(seconds * kRate), from = out.size() - n;
		for (size_t i = from; i < out.size(); ++i)
			sum += double(out[i]) * double(out[i]);
		return 20.0 * std::log10(std::sqrt(sum / double(n)) + 1e-9);
	};
	const double sounding = dB(a.run(1.0, [&](int at) {
		a.add(at, 0, juce::MidiMessage::controllerEvent(ch, 64, 127));
		a.add(at, 0, juce::MidiMessage::noteOn(ch, note, uint8_t(100)));
	}), 0.25);
	const auto held = stateOf(a.p);
	juce::TemporaryFile file; // the State pop-up's Save, and its Load below
	check(a.p.saveStateTo(file.getFile()).isEmpty(), "it saves the state to a file");
	auto level = [&](bool letGo, bool fromFile) { // the main output's last second of six
		Rig b;
		if (fromFile)
			b.p.loadStateFrom(file.getFile());
		else { // as REAPER opens a project: prepare, the state, prepare (private/daws/recordings/reaper-7.86-programs-stock.txt)
			b.p.setStateInformation(held.getData(), int(held.getSize()));
			b.p.prepareToPlay(kRate, b.block);
		}
		const auto out = b.run(6.0, [&](int at) {
			if (letGo) {
				b.add(at, 0, juce::MidiMessage::noteOff(ch, note));
				b.add(at, 0, juce::MidiMessage::controllerEvent(ch, 64, 0));
			}
		});
		return dB(out, 1.0);
	};
	const double letGo = level(true, false), opened = level(false, false), loaded = level(false, true);
	check(opened <= std::max(letGo + 6.0, -80.0), "saved sounding at " + juce::String(sounding, 1) + " dBFS, opened it lets go: " + juce::String(opened, 1) +
	                                                 " dBFS 5 s on, " + juce::String(letGo, 1) + " with the DAW's note-off and pedal-up");
	check(loaded <= std::max(letGo + 6.0, -80.0), "and loaded from the file: " + juce::String(loaded, 1) + " dBFS 5 s on");

	// Opened while the DAW holds a note and the pedal of its own: those stay held, and only the session's are let go
	// of (what a session saved next holds says so).
	auto heldIn = [](const juce::MemoryBlock &state, int channel, int key) { // -1: the pedal
		const auto tree = juce::ValueTree::readFromData(state.getData(), state.getSize());
		const auto *bits = tree["held"].getBinaryData();
		const size_t c = size_t(channel - 1);
		return bits != nullptr && bits->getSize() == 258 &&
		       ((static_cast<const uint8_t *>(bits->getData())[key < 0 ? 256 + c / 8 : c * 16 + size_t(key) / 8] >> (key < 0 ? c % 8 : size_t(key) % 8)) & 1) != 0;
	};
	check(heldIn(held, ch, note) && heldIn(held, ch, -1), "the session holds the note and the pedal");
	Rig c;
	c.run(0.5, [&](int at) {
		c.add(at, 0, juce::MidiMessage::controllerEvent(ch, 64, 127));
		c.add(at, 0, juce::MidiMessage::noteOn(ch, note + 4, uint8_t(100)));
	});
	c.p.setStateInformation(held.getData(), int(held.getSize()));
	c.run(0.5);
	const auto after = stateOf(c.p);
	check(heldIn(after, ch, note + 4) && heldIn(after, ch, -1) && !heldIn(after, ch, note),
	      "opened while the DAW holds a note and the pedal: those stay held, the session's note is let go of");
}

// POWER off and on in the very first start, which a machine's own thread may still be at: it comes up all the same,
// as loud as one left alone. (ob-poly-xp and ob-poly-1000 with no tuning kept from an earlier start: the tuned machine
// waited for good behind the one that POWER had swapped out, and the plugin stayed silent.)
void testPowerInFirstStart()
{
	struct Folder { // never the user's own tuning
		juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("lemustest-warm", "");
		Folder() { lemus::warmFolderOverride() = dir; }
		~Folder()
		{
			lemus::warmFolderOverride() = juce::File();
			dir.deleteRecursively();
		}
	} folder;
	Rig r;
	if (!r.ok())
		return;
	auto power = handsOn(*r.p.machineProcessor()).power;
	if (auto *q = r.param("power"))
		power = [q](bool on) { q->setValueNotifyingHost(on ? 1.0f : 0.0f); };
	if (!power)
		return;
	heading("POWER off and on in the first start");
	auto loudest = [](Rig &rig, float enough) { // its notes, past its power-on and its firmware's boot
		float top = 0;
		rig.run(4.0);
		for (int k = 0; k < 10 && top < enough; ++k) // (ro-drums-78 takes 10 s to come up after any POWER)
			top = std::max({top, rig.playSomething(1), rig.playSomething(10)});
		return top;
	};
	r.p.setNonRealtime(false); // as a DAW plays: no block waits for the start
	r.run(0.1);
	power(false);
	r.run(0.1);
	power(true);
	r.run(0.1);
	r.p.setNonRealtime(true); // now they do, and a tuning takes its time
	auto *dog = std::exchange(Rig::s_dog, nullptr);
	r.run(0.1);
	Rig::s_dog = dog;
	Rig alone;
	const float want = loudest(alone, 0.003f), after = loudest(r, 0.5f * want);
	check(want >= 0.003f && after > 0.5f * want && after < 2 * want, "it plays (peak " + juce::String(after, 3) + ", one left alone " + juce::String(want, 3) + ")");
}

// Nothing the audio thread does takes memory: asking for it can wait on another thread and drop out. (The
// MS-20 lowered every control's name on each knob move, 34-62 % of its cost; te-comp-2a took 128 KB going
// to sleep; ob-poly-xp's MIDI deque every 4 KB; al-fx-quad2 swapped its MIDI out buffer away each block; and
// ro-drums-909's BD PITCH parsed its netlist again, 8.9 M instructions a move: a part a control moves is set in
// the parsed netlist. 23 machines failed this when it was written, 2026-12-24.) Working memory is a member,
// its room taken when the machine is built or loaded.
void testAudioThreadMemory()
{
	heading("Memory on the audio thread");
	Rig r;
	if (noRoms(r))
		return;
	r.settle();
	const auto hands = handsOn(*r.p.machineProcessor());
	r.sent = 0;
	{ // the count itself
		t_allocs = 0;
		t_counting = true;
		void *volatile p = std::malloc(100);
		p = std::realloc(p, 100000);
		delete new (std::nothrow) juce::MidiMessage(juce::MidiMessage::createSysExMessage("\x7e\x7f\x06\x01 and more", 13));
		t_counting = false;
		std::free(p);
		check(t_allocs >= (kCountsMalloc ? 4 : 1), kCountsMalloc ? "malloc, realloc, operator new and a SysEx message are seen" : "operator new is seen (malloc isn't on this system)");
		t_placeCount = 0;
	}
	// Plays it and says whether that took memory. Code a DSP emulator hasn't run yet it compiles, which takes
	// some: then it plays again, and the second time must take none.
	auto none = [&](const juce::String &what, const std::function<void()> &play) {
		play();
		for (int again = 0; again < 5 && allCompiling(); ++again) {
			std::printf("      %s: %ld times, all to compile code the DSP hadn't run yet; once more\n", what.toRawUTF8(), r.takeAllocs());
			t_placeCount = 0;
			play();
		}
		const long n = r.takeAllocs();
		if (cantTell(hands, what, n))
			return;
		check(n == 0, what + (n == 0 ? juce::String(": none taken") : ": taken " + juce::String(int64_t(n)) + " times"));
		if (n > 0)
			printPlaces();
	};
	const auto in = testSignal(int(3 * kRate) + r.block);
	auto input = [&](int at) {
		if (!LemusProcessor::kInstrument)
			for (int c = 0; c < std::min(2, r.p.getTotalNumInputChannels()); ++c)
				r.buffer.copyFrom(c, 0, in, c, at % int(3 * kRate), r.block);
	};
	if (LemusProcessor::kInstrument)
		none("100 notes in 2.5 s", [&] {
			r.run(3.0, [&](int at) {
				for (int k = 0; k < 100; ++k) {
					r.add(at, k * 1200, juce::MidiMessage::noteOn(r.channel, 36 + k % 36, uint8_t(20 + k)));
					r.add(at, k * 1200 + 2000, juce::MidiMessage::noteOff(r.channel, 36 + k % 36));
				}
			});
		});
	else
		none("sound through it", [&] { r.run(3.0, input); });
	none("controllers, pitch bend and pressure", [&] {
		r.run(3.0, [&](int at) {
			input(at);
			for (int k = 0; k < 100; ++k) {
				r.add(at, k * 1200, juce::MidiMessage::controllerEvent(r.channel, k % 2 != 0 ? 1 : 7, k));
				r.add(at, k * 1200 + 300, juce::MidiMessage::pitchWheel(r.channel, 8192 + 40 * k));
				r.add(at, k * 1200 + 600, juce::MidiMessage::channelPressureChange(r.channel, k));
			}
			r.add(at, 130000, juce::MidiMessage::controllerEvent(r.channel, 7, 100));
			r.add(at, 130000, juce::MidiMessage::controllerEvent(r.channel, 1, 0));
			r.add(at, 130000, juce::MidiMessage::pitchWheel(r.channel, 8192));
		});
	});
	// Each maker's, so one is the unit's own and goes into its MIDI IN; the tuning a DAW sends at Play; the request
	// for an identity, which some answer. 9 KB take 3 s on the cable, and notes play behind them.
	none("SysEx in, short, 300 bytes and 9 KB, and notes behind it", [&] {
		for (const std::vector<uint8_t> &maker : {std::vector<uint8_t>{0x7e, 0x7f, 0x06, 0x01}, {0x7f, 0x7f, 0x04}, {0x10, 0x7f}, {0x18, 0x7f}, {0x1c, 0x7f}, {0x40, 0x7f}, {0x41, 0x7f},
		                                          {0x42, 0x7f}, {0x43, 0x7f}, {0x00, 0x00, 0x0e, 0x7f}, {0x00, 0x20, 0x29, 0x7f}, {0x00, 0x20, 0x33, 0x7f}})
			for (const size_t size : {maker.size(), size_t(300), size_t(9000)}) {
				auto bytes = maker;
				bytes.resize(size, 0);
				r.run(0.05, [&](int at) {
					input(at);
					r.add(at, 0, juce::MidiMessage::createSysExMessage(bytes.data(), int(size)));
				});
			}
		r.run(4.0, [&](int at) {
			input(at);
			for (int k = 0; k < 40; ++k) {
				r.add(at, k * 4800, juce::MidiMessage::noteOn(r.channel, 36 + k % 36, uint8_t(100)));
				r.add(at, k * 4800 + 2400, juce::MidiMessage::noteOff(r.channel, 36 + k % 36));
			}
		});
	});
	// every control a DAW can automate, moved between two blocks while it plays (the others are the unit's
	// parts and settings, changed by hand)
	juce::StringArray took;
	none("every control moved", [&] {
		took.clear();
		for (auto *q : r.p.machineProcessor()->getParameters()) {
			if (!q->isAutomatable())
				continue;
			const float was = q->getValue();
			const long before = r.allocs;
			for (const float v : {std::fmod(was + 0.37f, 1.0f), was}) {
				q->setValueNotifyingHost(v);
				r.run(0.02, [&](int at) {
					input(at);
					r.add(at, 0, juce::MidiMessage::noteOn(r.channel, 48, uint8_t(100)));
					r.add(at, 600, juce::MidiMessage::noteOff(r.channel, 48));
				});
			}
			if (r.allocs != before)
				took.add(q->getName(40));
		}
	});
	if (!took.isEmpty())
		std::printf("      by %s\n", took.joinIntoString(", ").toRawUTF8());
	// and by the DAW's automation, which a format's wrapper hands over on the audio thread
	none("every control automated", [&] {
		took.clear();
		const auto &slots = r.p.getParameters();
		const auto &params = r.p.machineProcessor()->getParameters();
		for (int k = 0; k < params.size(); ++k) {
			if (!params[k]->isAutomatable())
				continue;
			const float was = slots[k]->getValue();
			const long before = r.allocs;
			for (const float v : {std::fmod(was + 0.37f, 1.0f), was}) {
				t_allocs = 0;
				t_counting = true;
				slots[k]->setValue(v);
				slots[k]->sendValueChangedMessageToListeners(v);
				t_counting = false;
				r.allocs += t_allocs;
				r.run(0.02, input);
			}
			if (r.allocs != before)
				took.add(slots[k]->getName(40));
		}
	});
	if (!took.isEmpty())
		std::printf("      by %s\n", took.joinIntoString(", ").toRawUTF8());
	if (hands.send)
		none("what makes it send MIDI", [&] { hands.send(passing(r)); });
	if (hands.power)
		none("POWER off and on", [&] {
			hands.power(false);
			r.run(0.5, input);
			hands.power(true);
			r.run(4.0, [&](int at) {
				input(at);
				r.add(at, 144000, juce::MidiMessage::noteOn(r.channel, 48, uint8_t(100)));
				r.add(at, 168000, juce::MidiMessage::noteOff(r.channel, 48));
			});
		});
	if (kSync) {
		r.sync(true);
		r.run(0.5);
		r.takeAllocs();
		t_placeCount = 0;
		none("SYNC on and the DAW playing", [&] {
			r.head.playing = true;
			r.run(4.0);
		});
		none("the DAW stopping", [&] {
			r.head.playing = false;
			r.run(0.5);
		});
		r.sync(false);
	}
	if (auto *patterns = r.param("patterns")) {
		patterns->setValueNotifyingHost(1.0f);
		r.run(1.0);
		r.takeAllocs();
		t_placeCount = 0;
		const uint8_t tuning[] = {0x7f, 0x7f, 0x08, 0x02, 0x00, 0x01, 0x3c, 0x3c, 0x00, 0x00}; // (Logic sends such ones at Play)
		const auto keys = [&](int at) { // back to back, over one another and two at once, a key every half second, from the first pattern's
			r.add(at, 0, juce::MidiMessage::createSysExMessage(tuning, int(sizeof(tuning))));
			for (int k = 0; k < 7; ++k) {
				r.add(at, 24000 * k, juce::MidiMessage::noteOn(r.channel, 24 + 7 * (k % 4), uint8_t(100)));
				r.add(at, 24000 * (k + 1) + 6000 * (k % 3), juce::MidiMessage::noteOff(r.channel, 24 + 7 * (k % 4)));
			}
		};
		none("SYNC on PATTERN, notes with the DAW playing", [&] {
			r.head.playing = true;
			r.run(4.5, keys);
		});
		none("and with it stopped", [&] {
			r.head.playing = false;
			r.run(4.5, keys);
		});
		patterns->setValueNotifyingHost(0.0f);
		r.run(0.5);
	}
	none("falling asleep, and asleep", [&] { r.run(12.0); });
	// two long dumps in each of two short blocks: held back for the latency (host/HeldMidi.h), all four come out in one
	// block, and its buffer grew
	if (kId == "tr909")
		none("240 KB of SysEx in 64 samples", [&] {
			const std::vector<uint8_t> dump(60000, 0x41);
			const int block = r.block;
			for (const int size : {32, 32, block}) {
				r.block = size;
				r.buffer.setSize(r.buffer.getNumChannels(), size);
				r.run(size / kRate * (size == block ? 8 : 1), [&](int at) {
					for (int k = 0; k < 2 && size < block; ++k)
						r.add(at, 0, juce::MidiMessage::createSysExMessage(dump.data(), int(dump.size())));
				});
			}
		});
	if (LEMUS_MIDI_OUT && r.sent == 0 && !hands.send)
		std::printf("      nothing came out of its MIDI OUT in all this: what it sends isn't covered\n");
	else if (LEMUS_MIDI_OUT)
		check(r.sent > 0, juce::String(r.sent) + " messages came out of its MIDI OUT in all this");
}

// The queue in front of a unit's MIDI IN never takes more room while what waits fits it, a stream that never
// lets it empty included: the bytes read give theirs back. (Nearly full it grew, on the audio thread.)
void testFifo()
{
	heading("The queue at MIDI IN");
	for (const size_t waiting : {size_t(1), size_t(100), size_t(33000), lemus::ByteFifo::kRoom}) {
		lemus::ByteFifo f;
		uint32_t in = 0, out = 0;
		bool same = true;
		auto next = [](uint32_t &n) { return uint8_t(++n * 2654435761u >> 24); };
		t_allocs = 0;
		t_counting = true;
		for (size_t i = 0; i < waiting; ++i)
			f.push_back(next(in));
		for (int i = 0; i < 1000000; ++i) {
			same = same && f.front() == next(out);
			f.pop_front();
			f.push_back(next(in));
		}
		t_counting = false;
		check(same && f.size() == waiting && t_allocs == 0, "a million bytes through it, " + juce::String(int(waiting)) + " waiting: in order, " + (t_allocs == 0 ? juce::String("no more room taken") : "room taken " + juce::String(int64_t(t_allocs)) + " times"));
	}
	t_placeCount = 0;
}

// The same from the first block on, which testAudioThreadMemory's settle() hides: a machine loaded into a song that
// plays, its first notes, POWER off and on, and a session opened over it. What was swapped out goes back on the
// message thread too: giving memory back takes the same lock. (mo-mono-mmd took memory 150 times in its first
// 4 s, for the linear mode's matrices and the band-limited steps' table; ko-semi-20 238 times, and 78 at POWER on;
// ob-poly-xp's old machine, some hundreds of blocks, went back on the audio thread. 2026-12-25.)
void testStartMemory()
{
	heading("Memory on the audio thread from the first block, and at POWER on");
	Rig r;
	if (noRoms(r))
		return;
	const auto hands = handsOn(*r.p.machineProcessor());
	r.takeAllocs();
	t_countFrees = true;
	{
		void *volatile p = std::malloc(100);
		void *volatile q = ::operator new(100);
		t_counting = true;
		std::free(p);
		::operator delete(q);
		t_counting = false;
		check(t_frees == (kCountsMalloc ? 2 : 1), kCountsMalloc ? "free and operator delete are seen" : "operator delete is seen (free isn't on this system)");
	}
	t_placeCount = 0;
	t_frees = 0;
	auto none = [&](const juce::String &what, const std::function<void()> &play) {
		play();
		const long taken = r.takeAllocs(), back = std::exchange(t_frees, 0);
		if (allCompiling()) { // code the DSP hadn't run yet (testAudioThreadMemory)
			std::printf("      %s: %ld times, all to compile code the DSP hadn't run yet\n", what.toRawUTF8(), taken);
			t_placeCount = 0;
			return;
		}
		if (cantTell(hands, what, taken + back))
			return;
		check(taken + back == 0, what + (taken + back == 0 ? juce::String(": none taken, none given back")
		                                                  : ": taken " + juce::String(int64_t(taken)) + " times, given back " + juce::String(int64_t(back))));
		if (taken + back > 0)
			printPlaces();
	};
	auto notes = [&] {
		r.playSomething(1);
		r.playSomething(10);
	};
	auto power = hands.power;
	if (auto *q = r.param("power"))
		power = [q](bool on) { q->setValueNotifyingHost(on ? 1.0f : 0.0f); };
	none("the first 4 s", [&] { r.run(4.0); });
	none("the first notes", notes);
	none("falling asleep", [&] { r.run(12.0); }); // (the sections' sleep detectors take their room as each first runs)
	if (power) {
		power(false);
		none("POWER off", [&] { r.run(3.0); });
		power(true);
		none("POWER on", [&] { r.run(4.0); });
		none("the first notes after it", notes);
	}
	const auto state = stateOf(r.p);
	r.p.setStateInformation(state.getData(), int(state.getSize()));
	none("a session opened over it", [&] {
		r.run(4.0);
		notes();
	});
	if (LemusProcessor::kInstrument) { // one saved with a note and the pedal held, let go of in its first block
		r.run(0.5, [&](int at) {
			r.add(at, 0, juce::MidiMessage::controllerEvent(r.channel, 64, 127));
			r.add(at, 0, juce::MidiMessage::noteOn(r.channel, 60, uint8_t(100)));
		});
		const auto held = stateOf(r.p);
		r.run(0.5, [&](int at) {
			r.add(at, 0, juce::MidiMessage::noteOff(r.channel, 60));
			r.add(at, 0, juce::MidiMessage::controllerEvent(r.channel, 64, 0));
		});
		r.takeAllocs();
		t_frees = 0;
		r.p.setStateInformation(held.getData(), int(held.getSize()));
		none("a session saved with a note held, opened over it", [&] {
			r.run(4.0);
			notes();
		});
	}
	t_countFrees = false;
}

// A tempo, a song place or an input that isn't a number, or is far out of range: the machine comes
// back from every block, gives only finite sound, and plays as before once the DAW makes sense again.
// (A NaN in a filter's state silenced al-fx-quad and al-fx-quad2 until a reset: such input is silence before
// it reaches any state. The shell makes the tempo and the song place safe, LemusProcessor's PlayHead.)
void testBadNumbers()
{
	heading("Numbers that make no sense from the DAW");
	Rig r;
	if (noRoms(r))
		return;
	r.settle();
	const float before = r.playSomething(r.channel);
	const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
	const double places[] = {nan, inf, -inf, 1e300, -1e300, 1e15, -7.3};
	const double tempos[] = {nan, inf, -inf, 0, -120, 1e300, 1e-300};
	auto sane = [&] {
		r.head.playing = false;
		r.head.ppq = 0;
		r.head.bpm = 120;
	};
	if (LemusProcessor::kInstrument) {
		r.sync(true);
		r.run(0.2);
		for (const bool running : {false, true}) // it comes at Play, and while it plays
			for (int k = 0; k < 14; ++k) {
				sane();
				r.run(0.05);
				r.head.playing = true;
				if (running)
					r.run(0.3);
				const double v = k < 7 ? places[k] : tempos[k - 7];
				if (Rig::s_dog != nullptr)
					Rig::s_dog->doing = juce::String(k < 7 ? "a song place of " : "a tempo of ") + juce::String(v) + (running ? " while it plays" : " at Play");
				r.run(0.05, [&](int) { (k < 7 ? r.head.ppq : r.head.bpm) = v; });
			}
		check(r.finite, "a song place or a tempo that isn't a number: every block comes back, its sound finite");
		sane();
		r.run(0.2);
		r.sync(false);
		r.run(3.0);
	}
	const int ins = r.p.getTotalNumInputChannels();
	if (Rig::s_dog != nullptr)
		Rig::s_dog->doing = "an input that isn't a number";
	if (!LemusProcessor::kInstrument && ins > 0) {
		for (const float v : {nan, inf, -inf, 1e30f})
			r.run(0.05, [&](int at) {
				for (int c = 0; c < ins; ++c)
					for (int i = at == 0 ? 5 : 0; i < r.block; i += 7)
						r.buffer.setSample(c, i, v);
			});
		check(r.finite, "an input that isn't a number: its sound stays finite");
		r.run(6.0);
	}
	if (LemusProcessor::kInstrument && r.p.machine()->sideChain.isNotEmpty()) {
		Rig s(128, true); // with its audio input on in the DAW
		s.channel = r.channel;
		s.run(5.0);
		const float first = s.playSomething(s.channel);
		s.run(1.0);
		const int in = s.p.getTotalNumInputChannels();
		for (const float v : {nan, inf, -inf, 1e30f})
			s.run(0.05, [&](int at) {
				s.add(at, 0, juce::MidiMessage::noteOn(s.channel, 48, uint8_t(100)));
				s.add(at, 1200, juce::MidiMessage::noteOff(s.channel, 48));
				for (int c = 0; c < in; ++c)
					for (int i = at == 0 ? 5 : 0; i < s.block; i += 7)
						s.buffer.setSample(c, i, v);
			});
		s.run(6.0);
		const float then = s.playSomething(s.channel);
		check(in > 0 && s.finite && first > 0.003f && then > 0.5f * first && then < 2.0f * first,
		      "its audio input fed such numbers: its sound stays finite and it plays on (peak " + juce::String(first, 3) + ", after " + juce::String(then, 3) + ")");
	}
	if (Rig::s_dog != nullptr)
		Rig::s_dog->doing = "playing afterwards";
	const float after = r.playSomething(r.channel);
	check(r.finite && before > 0.003f && after > 0.5f * before && after < 2.0f * before,
	      "and it plays as before after them (peak " + juce::String(before, 3) + ", after " + juce::String(after, 3) + ")");
}

// A tail's last samples are so small that a processor takes many times as long over each: the shell looks at the
// input before the machines' own guard is up, so it has one too. (Squared without it, they underflow.)
void testTinyInput()
{
	heading("An input almost at zero");
	juce::AudioBuffer<float> b(2, 512);
	for (int c = 0; c < 2; ++c)
		juce::FloatVectorOperations::fill(b.getWritePointer(c), 1.0e-40f, 512);
	std::feclearexcept(FE_ALL_EXCEPT);
	LemusProcessor::checkInput(b, 2);
	const bool none = std::fetestexcept(FE_UNDERFLOW) == 0;
	check(none && b.getSample(1, 511) == 1.0e-40f, "the shell looks at it with no arithmetic on such numbers, and leaves it as it is");
}

// Channels that are only inputs (an effect's side-chain, a synth's audio input beside a mono output) are the
// host's own memory in an AU, which may be read-only: nothing writes there, with the machine loaded or waiting
// for its ROMs, whatever comes in. (al-comp-3630 zeroed its side-chain, and the shell mended bad samples in place.)
void testInputOnly()
{
	const auto folder = [](const char *name) { return juce::File(juce::String(LEMUS_PRIVATE_DIR) + name); };
	bool any = false;
	for (const bool roms : {true, false})
		for (const auto &out : {juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono()}) {
			lemus::romfolder::setOverride(folder(roms ? "/roms" : "/no-such-folder"));
			LemusProcessor p;
			auto layout = p.getBusesLayout();
			for (int b = 0; b < layout.inputBuses.size(); ++b)
				layout.inputBuses.getReference(b) = !LemusProcessor::kInstrument && b == 0 ? out : juce::AudioChannelSet::stereo();
			layout.outputBuses.getReference(0) = out;
			constexpr int kBlock = 512;
			if (!p.setBusesLayout(layout) || p.getTotalNumInputChannels() <= p.getTotalNumOutputChannels())
				continue;
			if (!std::exchange(any, true))
				heading("Channels that are only inputs");
			if (roms && p.machine() == nullptr) {
				skip(s_test, kNoRoms);
				continue;
			}
			p.setNonRealtime(true);
			p.setRateAndBufferSizeDetails(kRate, kBlock);
			p.prepareToPlay(kRate, kBlock);
			const int outs = p.getTotalNumOutputChannels(), ins = p.getTotalNumInputChannels();
			juce::AudioBuffer<float> b(ins, kBlock), given(ins, kBlock);
			juce::Random random(1);
			bool kept = true, finite = true;
			for (int i = 0; i < 400; ++i) {
				for (int c = 0; c < ins; ++c)
					for (int k = 0; k < kBlock; ++k)
						given.setSample(c, k, 0.2f * random.nextFloat() - 0.1f);
				if (i % 100 == 99) // and samples that make no sense
					for (int c = 0; c < ins; ++c)
						for (const float v : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), 1.0e30f})
							given.setSample(c, 100 + random.nextInt(300), v);
				b.makeCopyOf(given, true);
				juce::MidiBuffer midi;
				if (i % 100 == 0)
					midi.addEvent(juce::MidiMessage::noteOn(1, 48, uint8_t(100)), 0);
				p.processBlock(b, midi);
				for (int c = 0; c < outs; ++c)
					for (int k = 0; k < kBlock; ++k)
						finite = finite && (std::isfinite(b.getSample(c, k)) || p.machine() == nullptr);
				for (int c = outs; c < ins; ++c)
					kept = kept && std::memcmp(b.getReadPointer(c), given.getReadPointer(c), sizeof(float) * kBlock) == 0;
			}
			check(kept && finite, juce::String(ins) + " in, " + juce::String(outs) + " out" + (p.machine() != nullptr ? "" : ", waiting for its ROMs") +
			                          ": what the host has on the other " + juce::String(ins - outs) + " stays as it was" + (finite ? "" : ", but the sound isn't finite"));
		}
	lemus::romfolder::setOverride(folder("/roms"));
}

// The standalone app: a machine with an input has the switch for it (nothing else can turn the input
// on there), and a session saved in a DAW with SYNC on loads with it off (there is no transport).
void testApp()
{
	if (LEMUS_STANDALONE == 0)
		return;
	heading("The standalone app");
	Rig r;
	if (noRoms(r))
		return;
	if (LemusProcessor::kInstrument && r.p.machine()->sideChain.isNotEmpty())
		check(dynamic_cast<StandaloneInputUser *>(r.p.machineProcessor()) != nullptr,
		      "it has an audio input (" + r.p.machine()->sideChain + "), so it takes the app's input switch (host/StandaloneInput.h)");
	if (!kSync)
		return;
	r.sync(true);
	const auto saved = stateOf(r.p);
	auto loaded = [&](juce::AudioProcessor::WrapperType as) {
		const auto was = std::exchange(juce::PluginHostType::jucePlugInClientCurrentWrapperType, as);
		float v = -1;
		{
			Rig b;
			b.p.setStateInformation(saved.getData(), int(saved.getSize()));
			b.run(0.1);
			if (auto *s = b.param("sync"))
				v = s->getValue();
		}
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = was;
		return v;
	};
	check(loaded(juce::AudioProcessor::wrapperType_VST3) > 0.5f, "a session with SYNC on loads with it on in a DAW");
	check(std::abs(loaded(juce::AudioProcessor::wrapperType_Standalone)) < 0.5f, "and with it off in the app, which has no transport to follow");
}

// ---- SYNC: the DAW's loops, and Play from anywhere (machines/<id>/tests/pattern.cpp puts the pattern in).

// The sound's level, a value a millisecond.
std::vector<double> levels(const std::vector<float> &x)
{
	const size_t ms = size_t(kRate / 1000);
	std::vector<double> e(x.size() / ms, 0.0);
	for (size_t k = 0; k < e.size(); ++k) {
		double s = 0;
		for (size_t i = k * ms; i < std::min(x.size(), (k + 4) * ms); ++i)
			s += double(x[i]) * x[i];
		e[k] = std::sqrt(s);
	}
	return e;
}

// How much later than `ref` (levels that repeat from its end to its start) `x` plays, over `length` ms
// from `at`: the shift that fits best, up to half of ref either way, and how well it fits (1: alike).
struct Fit {
	double late = 0, match = -1;
};
Fit fitOf(const std::vector<double> &ref, const std::vector<double> &x, int at, int length)
{
	const int n = int(ref.size());
	if (n == 0 || at + length > int(x.size()))
		return {};
	const auto mean = [](auto first, auto last) { return std::accumulate(first, last, 0.0) / double(last - first); };
	const double mr = mean(ref.begin(), ref.end()), mx = mean(x.begin() + at, x.begin() + at + length);
	Fit best;
	for (int k = 0; k <= n; ++k) {
		const int l = k % 2 == 0 ? k / 2 : -(k + 1) / 2; // the smallest shifts first: they win a tie
		double rx = 0, rr = 0, xx = 0;
		for (int i = 0; i < length; ++i) {
			const double r = ref[size_t(((i - l) % n + n) % n)] - mr, v = x[size_t(at + i)] - mx;
			rx += r * v, rr += r * r, xx += v * v;
		}
		if (const double c = rx / std::sqrt(rr * xx + 1e-30); c > best.match + 0.005)
			best = {double(l), c};
	}
	return best;
}

// Memory taken on the audio thread since it was last counted: none, but to compile a DSP's code (Hands::compiles).
void takenMeanwhile(Rig &r)
{
	const auto hands = handsOn(*r.p.machineProcessor());
	const bool compiling = hands.compiles && allCompiling();
	const long n = r.takeAllocs();
	if (cantTell(hands, "SYNC", n))
		return;
	check(n == 0 || compiling, "memory on the audio thread meanwhile: taken " + juce::String(int64_t(n)) + " times" + (compiling ? ", all to compile code the DSP hadn't run yet" : ""));
	if (n > 0 && !compiling)
		printPlaces();
	t_placeCount = 0;
}

void testSync()
{
	if (kSequencer != "sync")
		return;
	heading("SYNC: the DAW's loops, and Play from anywhere");
#if !LEMUS_PATTERN
	check(false, "machines/" + kId + "/tests/pattern.cpp puts in a pattern to play (tests/pattern.h)");
#else
	Rig r;
	if (noRoms(r))
		return;
	// one that loads without a ROM can still need it for its sequencer (ro-mono-303)
	if (!LemusProcessor::missingRoms(*findMachine(kId)).empty()) {
		skip(s_test, "not every ROM for " + kId + " is in the private folder");
		return;
	}
	r.settle();
	if (Rig::s_dog != nullptr)
		Rig::s_dog->doing = "putting the pattern in";
	const auto pattern = setUpPattern(*r.p.machineProcessor(), [&](double seconds) { r.run(seconds); });
	if (Rig::s_dog != nullptr)
		Rig::s_dog->doing = "SYNC";
	r.p.setNonRealtime(false); // as a DAW plays (host/Follow.h: one that renders plays on past its loop's end)
	r.takeAllocs();
	constexpr double kLoop = 8; // beats: 2 bars
	constexpr double kLate = 8; // ms: under half a clock at any tempo here (each machine's own tests time it closer)
	auto ms = [&](double beats) { return juce::roundToInt(beats * 60000.0 / r.head.bpm); };
	auto stop = [&] {
		r.head.playing = false;
		r.run(0.7);
	};
	// What the DAW puts on its timeline from here: the latency the machine reports taken off.
	auto lined = [&](std::vector<float> x) {
		x.erase(x.begin(), x.begin() + std::min(int(x.size()), r.p.getLatencySamples()));
		return levels(x);
	};
	auto run = [&](double seconds) { return lined(r.run(seconds + r.p.getLatencySamples() / kRate)); };
	auto play = [&](double from, double beats) {
		r.head.ppq = from;
		r.head.playing = true;
		return run(beats * 60.0 / r.head.bpm + 0.01);
	};
	// how late, whole times through the pattern left out
	auto fold = [&](double late, double beats) {
		const double p = beats * 60000.0 / r.head.bpm;
		return late - std::round(late / p) * p;
	};
	auto say = [](const Fit &f) { return juce::String(f.late, 0) + " ms late, match " + juce::String(f.match, 2); };
	bool first = true;
	std::vector<double> ref120;
	for (const double bpm : {120.0, 97.0}) { // (at 97 the loop's end is inside a block)
		r.head.bpm = bpm;
		stop();
		const auto through = play(0, 2 * kLoop); // played through, to compare with: bars 3 and 4
		stop();
		const std::vector<double> ref(through.begin() + ms(kLoop), through.begin() + ms(2 * kLoop));
		if (std::exchange(first, false)) {
			// the pattern tells a step early or late: moved by any number of 16ths it doesn't fit itself
			double alike = 0;
			for (int k = 1; k < int(pattern.beats * 4); ++k) {
				std::vector<double> moved(ref);
				std::rotate(moved.begin(), moved.begin() + ms(k * 0.25), moved.end());
				double rm = 0, rr = 0;
				const double mean = std::accumulate(ref.begin(), ref.end(), 0.0) / double(ref.size());
				for (size_t i = 0; i < ref.size(); ++i)
					rm += (ref[i] - mean) * (moved[i] - mean), rr += (ref[i] - mean) * (ref[i] - mean);
				alike = std::max(alike, rm / (rr + 1e-30));
			}
			const double top = *std::max_element(ref.begin(), ref.end());
			check(top > 0.02 && alike < 0.95, "the pattern plays, and its steps differ (moved by a step it matches itself " + juce::String(alike, 2) + " at most)");
		}
		for (const bool told : {true, false}) {
			if (!told && bpm != 120)
				continue;
			r.head.looping = true;
			r.head.tellLoop = told;
			r.head.loopStart = 0;
			r.head.loopEnd = kLoop;
			const int passes = 4;
			const auto x = play(0, passes * kLoop);
			r.head.looping = false;
			stop();
			juce::StringArray each;
			bool ok = true;
			double from = 0; // a bare clock goes on from the step it was at: every pass as the first
			for (int k = 0; k < passes; ++k) {
				auto f = fitOf(ref, x, ms(k * kLoop), ms(kLoop));
				if (k == 0 && !pattern.restarts)
					from = f.late;
				f.late = fold(f.late - from, pattern.beats);
				ok = ok && std::abs(f.late) <= kLate && f.match > 0.8;
				each.add(say(f));
			}
			check(ok, "a 2-bar loop at " + juce::String(bpm, 0) + " BPM" + (told ? "" : ", the DAW not telling where it loops") + ": every pass as played through (" +
			              each.joinIntoString("; ") + ")");
		}
		// Play in a loop's last bar: the next bar line is where the loop starts again (at 120 the wrap is
		// between two blocks, at 97 inside one)
		if (pattern.onBars)
			for (const double length : {4.0, 8.0}) {
				r.head.looping = r.head.tellLoop = true;
				r.head.loopStart = 0;
				r.head.loopEnd = length;
				const auto x = play(length - 2, 2 + 2 * length);
				r.head.looping = false;
				stop();
				const double before = *std::max_element(x.begin(), x.begin() + ms(2) - 5), after = *std::max_element(x.begin() + ms(2), x.end());
				juce::StringArray each;
				bool ok = before < 0.05 * after;
				for (int k = 0; k < 2; ++k) {
					auto f = fitOf(ref, x, ms(2 + k * length), ms(length));
					f.late = fold(f.late, pattern.beats);
					ok = ok && std::abs(f.late) <= kLate && f.match > 0.8;
					each.add(say(f));
				}
				check(ok, "Play in the last bar of a loop of " + juce::String(length / 4, 0) + " at " + juce::String(bpm, 0) + " BPM: nothing until it starts again (" +
				              juce::String(100 * before / after, 1) + " % of the pattern's level), then from step 1 (" + each.joinIntoString("; ") + ")");
			}
		if (bpm != 120)
			continue;
		ref120 = ref;
		// Play after a stop in the middle of a step, from a bar line (bar 2001 is past the last place
		// MIDI's Song Position can say) and from inside a bar
		for (const double from : {0.0, 16.0, 32.0, 8000.0, 9.5, 0.125}) {
			if (pattern.song > 0 && from >= pattern.song)
				continue;
			play(0, 1.625);
			stop();
			const bool onBar = std::fmod(from, 4.0) == 0;
			double line = std::ceil(from / kLoop) * kLoop; // compared from the next odd bar line
			const double began = std::ceil((from - 5.0 / 24) / 4) * 4; // onBars: a bar just begun is still started
			if (pattern.onBars)
				line = began >= from ? began : began + kLoop;
			const auto x = play(from, line - from + kLoop);
			stop();
			if (pattern.onBars && began > from) {
				const double before = *std::max_element(x.begin(), x.begin() + ms(began - from) - 5), after = *std::max_element(x.begin() + ms(began - from), x.end());
				check(before < 0.05 * after, "Play inside a bar: nothing until the next bar line (" + juce::String(100 * before / after, 1) + " % of the pattern's level)");
			}
			auto f = fitOf(ref, x, ms(line - from), ms(kLoop));
			const bool anyStep = !pattern.onBars && pattern.song == 0 && (!onBar || !pattern.restarts); // on the DAW's 16ths, whichever step it is
			f.late = fold(f.late, anyStep ? 0.25 : pattern.beats);
			check(std::abs(f.late) <= kLate && f.match > 0.8, "Play from bar " + juce::String(int(from / 4) + 1) + (onBar ? "" : " beat " + juce::String(std::fmod(from, 4.0) + 1, 3)) +
			                                                    (anyStep ? ": on the DAW's 16ths (" : ": from the pattern's step 1 (") + say(f) + ")");
		}
	}
	r.head.bpm = 120;
	// A DAW that plays and tells its tempo but not where it is: one start, and a steady clock from it. (The place
	// was 0 at every block: em-drums-d ran four times too fast, al-drums-16 and ka-drums-100 started again and again.)
	{
		r.head.tellPlace = false;
		const auto x = play(0, 2 * kLoop);
		r.head.tellPlace = true;
		stop();
		auto one = fitOf(ref120, x, 0, ms(kLoop)), two = fitOf(ref120, x, ms(kLoop), ms(kLoop));
		if (!pattern.restarts)
			two.late -= std::exchange(one.late, 0.0);
		one.late = fold(one.late, pattern.beats), two.late = fold(two.late, pattern.beats);
		check(std::abs(one.late) <= kLate && std::abs(two.late) <= kLate && one.match > 0.8 && two.match > 0.8,
		      "a DAW that doesn't tell its place: the pattern plays as from the top (" + say(one) + "; " + say(two) + ")");
	}
	// A click on the timeline just after Play, the clocks of its 16th still going out, and just before a loop's end,
	// the stop and start for it already sent; and the loop switched off there. (em-drums-12 sent every clock it
	// had skipped in one block, ro-drums-78 for seconds.)
	for (const int kind : {0, 1, 2}) {
		const double late = r.block / kRate;
		r.head.ppq = kind == 0 ? 0.125 : 0;
		r.head.looping = kind > 0;
		r.head.loopStart = 0;
		r.head.loopEnd = 4;
		r.head.playing = true;
		r.run(kind == 0 ? late : 2.0 - late); // (4 beats are 2 s, a whole number of blocks)
		r.head.looping = false;
		if (kind < 2)
			r.head.ppq = pattern.song > 0 ? 400 : 800;
		const auto x = run(kLoop * 0.5 + 0.02);
		stop();
		auto f = fitOf(ref120, x, kind < 2 ? 0 : juce::roundToInt(late * 1000), ms(kLoop));
		f.late = fold(f.late, pattern.song > 0 ? pattern.beats : 0.25);
		check(std::abs(f.late) <= kLate && f.match > 0.8, juce::String(kind == 0 ? "a jump just after Play" : kind == 1 ? "a jump just before a loop's end" : "a loop switched off just before its end") +
		                                                     ": on the DAW's 16ths (" + say(f) + ")");
	}
	// a loop with no bar line in it: there is none to wait for
	r.head.looping = r.head.tellLoop = true;
	r.head.loopStart = 9;
	r.head.loopEnd = 11;
	const auto inside = play(9, 8);
	r.head.looping = false;
	stop();
	check(*std::max_element(inside.begin(), inside.end()) > 0.02, "a loop inside a bar plays");
	// and one that starts just past a bar line, its wraps inside a block: the bar before it is no start for it
	{
		r.block = 960;
		r.p.setRateAndBufferSizeDetails(kRate, r.block);
		r.p.prepareToPlay(kRate, r.block);
		r.buffer.setSize(r.buffer.getNumChannels(), r.block);
		r.head.looping = true;
		r.head.loopStart = 4.1875;
		r.head.loopEnd = 6.1875;
		const auto past = play(5.25, 16);
		r.head.looping = false;
		stop();
		double least = 1;
		for (int k = 0; k < 7; ++k) // (each time round's second beat)
			least = std::min(least, *std::max_element(past.begin() + ms(2 * k + 1.95), past.begin() + ms(2 * k + 2.9)));
		check(least > 0.02, "a loop that starts just past a bar line plays every time round (level " + juce::String(least, 3) + " at least)");
	}
	// one that starts inside a bar, in long blocks: a pattern that waits for a bar line plays from the first in the
	// loop, not from its end (which is one too, but the DAW never gets there)
	if (pattern.onBars) {
		r.block = 2048;
		r.p.setRateAndBufferSizeDetails(kRate, r.block);
		r.p.prepareToPlay(kRate, r.block);
		r.buffer.setSize(r.buffer.getNumChannels(), r.block);
		r.head.looping = true;
		r.head.loopStart = 1;
		r.head.loopEnd = 8;
		const auto x = play(6, 2 + 7);
		r.head.looping = false;
		stop();
		const double before = *std::max_element(x.begin(), x.begin() + ms(5) - 5), after = *std::max_element(x.begin() + ms(5), x.end());
		check(before < 0.05 * after, "Play in a loop that starts inside a bar: nothing until the first bar line in it (" + juce::String(100 * before / after, 1) + " % of the pattern's level)");
	}
	// and one that starts just past a 16th, its end inside a block: every time round
	for (const int block : {1024, 128}) {
		r.block = block;
		r.p.setRateAndBufferSizeDetails(kRate, block);
		r.p.prepareToPlay(kRate, block);
		r.buffer.setSize(r.buffer.getNumChannels(), block);
		r.head.bpm = 120 * kRate / (57 * 1024 + 800); // (it ends 800 samples into a block of 1024)
		r.head.looping = true;
		r.head.loopStart = 9.02;
		r.head.loopEnd = 11.02;
		const auto past = play(9.02, 16);
		r.head.looping = false;
		stop();
		double least = 1;
		for (int k = 0; k < 8; ++k)
			least = std::min(least, *std::max_element(past.begin() + ms(2 * k + 1), past.begin() + ms(2 * k + 2))); // (its second beat: past what the first left sounding)
		check(least > 0.02, "a loop that starts just past a 16th plays every time round in blocks of " + juce::String(block) + " (level " + juce::String(least, 3) + " at least)");
	}
	const auto inBlocksOf = [&](int block) {
		r.block = block;
		r.p.setRateAndBufferSizeDetails(kRate, block);
		r.p.prepareToPlay(kRate, block);
		r.buffer.setSize(r.buffer.getNumChannels(), block);
	};
	// a loop of one bar, its wraps inside blocks of any length, a long one and a short one in turn: the first block after
	// one starts up to the last one's length past the loop's start, which is still where it starts (hr16, ka-drums-100 and
	// ya-drums-30 waited for the next bar: silent passes)
	{
		constexpr int kTimes = 40;
		inBlocksOf(4096);
		r.head.bpm = 240;
		r.head.looping = true;
		r.head.loopStart = r.head.ppq = 0;
		r.head.loopEnd = 4;
		r.head.playing = true;
		juce::Random any(1);
		std::vector<float> sound;
		const auto nextIs = [&](int block) {
			r.block = block;
			r.buffer.setSize(r.buffer.getNumChannels(), block, false, false, true);
		};
		for (int k = 0; int(sound.size()) < kTimes * int(kRate) + r.p.getLatencySamples(); ++k) {
			nextIs(1 + any.nextInt(k % 2 == 0 ? 4096 : 512));
			const auto part = r.run(r.block / kRate);
			sound.insert(sound.end(), part.begin(), part.end());
		}
		const auto x = lined(sound);
		r.head.looping = false;
		nextIs(512);
		r.run(0.25); // (to stop well inside the bar)
		stop();
		inBlocksOf(128);
		int silent = 0;
		for (int k = 0; k < kTimes; ++k) // (its second half: past what the last one left sounding)
			silent += *std::max_element(x.begin() + ms(4 * k + 2), x.begin() + ms(4 * k + 4) - 5) > 0.1 * *std::max_element(x.begin(), x.end()) ? 0 : 1;
		check(silent == 0, "a loop of a bar at 240 BPM in blocks of 1 to 4096 samples: " + juce::String(silent) + " of " + juce::String(kTimes) + " times round silent");
	}
	if (pattern.onBars) { // one just past the only bar line in reach, each time round's first block a 16th on: it plays, whichever bar line it takes for its start
		inBlocksOf(4000);
		r.head.bpm = 240;
		r.head.looping = true;
		r.head.loopStart = 4 + 1.0 / 48;
		r.head.loopEnd = 6 + 1.0 / 48;
		const auto x = play(4.25 + 1.0 / 48, 20);
		r.head.looping = false;
		stop();
		inBlocksOf(128);
		double least = 1;
		for (int k = 1; k < 10; ++k) // (each time round's second beat)
			least = std::min(least, *std::max_element(x.begin() + ms(2 * k + 1), x.begin() + ms(2 * k + 2) - 5));
		check(least > 0.02, "a loop of two beats just past a bar line, in blocks of 4000: it plays every time round (level " + juce::String(least, 3) + " at least)");
	}
	r.head.bpm = 120;
	if (pattern.onBars) { // a loop whose end is just past a bar line: that bar's first step comes before the wrap
		inBlocksOf(2048);
		r.head.looping = true;
		r.head.loopStart = 1;
		r.head.loopEnd = 8.015625;
		const auto x = play(6, 3);
		r.head.looping = false;
		stop();
		inBlocksOf(128);
		const double before = *std::max_element(x.begin(), x.begin() + ms(2) - 5), after = *std::max_element(x.begin() + ms(2), x.begin() + ms(2.5));
		check(before < 0.05 * after && after > 0.02, "a loop's end just past a bar line: the bar's first step plays (level " + juce::String(after, 3) + ")");
	}
	if (pattern.onBars) { // the DAW's bars off the clock's grid, and the only bar line in the loop just before its end: it still plays
		r.head.barLine = 0.0625;
		r.head.looping = true;
		r.head.loopStart = 1;
		r.head.loopEnd = 4.078125;
		const auto x = play(1, 3 * 3.078125);
		r.head.looping = false;
		r.head.barLine = {};
		stop();
		const double level = *std::max_element(x.begin(), x.end());
		check(level > 0.02, "a loop whose one bar line is just before its end, off the clock's grid: it plays (level " + juce::String(level, 3) + ")");
	}
	// A click on the timeline in steady play, to any place in a 16th: on the DAW's 16ths from there. (ro-drums-78 has 3
	// counts to a 16th and went on from the one it was at, 42 ms early or late.)
	{
		juce::StringArray off;
		for (int clocks = 0; clocks < 6; ++clocks) {
			play(0, 1);
			r.head.ppq = 14 + (clocks + 0.1) / 24;
			const double line = 16 - r.head.ppq;
			const auto x = run((line + kLoop) * 0.5 + 0.02);
			stop();
			auto f = fitOf(ref120, x, ms(line), ms(kLoop));
			f.late = fold(f.late, pattern.song > 0 ? pattern.beats : 0.25);
			if (std::abs(f.late) > kLate || f.match < 0.8)
				off.add("to " + juce::String(clocks) + " clocks into a 16th: " + say(f));
		}
		check(off.isEmpty(), "six jumps in steady play: on the DAW's 16ths" + (off.isEmpty() ? juce::String() : " (not " + off.joinIntoString("; ") + ")"));
	}
	if (pattern.onBars) { // bars shorter than what a start may be late by: a bar line is its own
		r.head.bar = {1, 32};
		const auto x = play(16, kLoop);
		r.head.bar = {4, 4};
		stop();
		auto f = fitOf(ref120, x, 0, ms(kLoop));
		f.late = fold(f.late, pattern.beats);
		check(std::abs(f.late) <= kLate && f.match > 0.8, "in 1/32 a pattern starts on its bar line too (" + say(f) + ")");
	}
	takenMeanwhile(r);
	check(r.finite, "every sample a number");
#endif
}

#if LEMUS_PATTERN
// What a DAW told, recorded (tests/recording.h), played to the machine: its sound, as the DAW put it on its timeline.
std::vector<float> playRecording(Rig &r, const lemus::test::Recording &daw)
{
	int most = 0;
	for (const auto &b : daw.blocks)
		most = std::max(most, b.n);
	r.p.setRateAndBufferSizeDetails(daw.rate, most);
	r.p.prepareToPlay(daw.rate, most);
	std::vector<float> sound;
	for (const auto &b : daw.blocks) {
		r.head.given = lemus::test::Recording::told(b);
		r.p.setNonRealtime(b.offline);
		r.block = b.n;
		r.buffer.setSize(r.buffer.getNumChannels(), b.n, false, false, true);
		const auto part = r.run(b.n / kRate); // (a block)
		sound.insert(sound.end(), part.begin(), part.end());
	}
	r.head.given = {};
	r.p.setNonRealtime(false);
	r.head.playing = false; // (it stops before the next one is prepared)
	r.block = 128;
	r.buffer.setSize(r.buffer.getNumChannels(), r.block);
	r.run(1.0);
	sound.erase(sound.begin(), sound.begin() + std::min(int(sound.size()), r.p.getLatencySamples()));
	return sound;
}
#endif

// What DAWs really do: every recording of one (tests/daws, tests/recording.h) played to the machine, and its sound held
// against its pattern at the places the DAW was at. LEMUS_DAWS=1 prints every stretch, to compare two builds.
void testRecordings()
{
	if (kSequencer != "sync")
		return;
	heading("SYNC in the DAWs recorded");
#if LEMUS_PATTERN
	if (!LemusProcessor::missingRoms(*findMachine(kId)).empty()) {
		skip(s_test, "not every ROM for " + kId + " is in the private folder");
		return;
	}
	using lemus::test::Recording;
	Rig r;
	if (noRoms(r))
		return;
	r.settle();
	const auto pattern = setUpPattern(*r.p.machineProcessor(), [&](double seconds) { r.run(seconds); });
	const bool all = std::getenv("LEMUS_DAWS") != nullptr;
	constexpr double kLate = 8; // ms
	// Where its steps sound, a value a millisecond: how much louder it gets
	const auto hits = [](const std::vector<float> &x, double rate) {
		const auto level = [&](double ms) {
			double s = 0;
			for (int64_t i = std::max(int64_t(0), int64_t(ms * rate / 1000)), to = std::min(int64_t(x.size()), int64_t((ms + 12) * rate / 1000)); i < to; ++i)
				s += double(x[size_t(i)]) * x[size_t(i)];
			return std::sqrt(s);
		};
		std::vector<double> e(size_t(double(x.size()) * 1000 / rate) + 1), up(e.size());
		for (size_t k = 0; k < e.size(); ++k)
			e[k] = level(double(k));
		for (size_t k = 12; k < e.size(); ++k)
			up[k] = std::max(0.0, e[k] - e[k - 12]);
		return up;
	};
	std::vector<double> ref; // 8 beats at 120: 4 s
	{
		Recording steady;
		Recording::Block b;
		b.n = 441;
		steady.blocks.assign(70, b);
		b.playing = true;
		for (int k = 0; k < 1700; ++k, b.ppq += 0.02) {
			b.bar = std::floor(b.ppq / 4 + 1e-9) * 4;
			steady.blocks.push_back(b);
		}
		const auto up = hits(playRecording(r, steady), steady.rate);
		ref.assign(up.begin() + 700 + 8000, up.begin() + 700 + 12000);
	}
	const double loudest = *std::max_element(ref.begin(), ref.end());
	auto files = juce::File(LEMUS_ROOT_DIR "/tests/daws").findChildFiles(juce::File::findFiles, false, "*.txt");
	files.sort();
	check(files.size() >= 9, "the recordings are there: " + juce::String(files.size()));
	r.takeAllocs();
	for (const auto &file : files) {
		const auto daw = Recording::read(file.getFullPathName().toStdString());
		if (daw.blocks.empty()) {
			check(false, file.getFileName() + " can be read");
			continue;
		}
		const auto truth = daw.truth();
		if (Rig::s_dog != nullptr)
			Rig::s_dog->doing = file.getFileName();
		const auto x = hits(playRecording(r, daw), daw.rate);
		const auto ms = [&](int64_t sample) { return double(sample) * 1000 / daw.rate; };
		const auto placeAt = [&](double at) { return truth.place[std::min(truth.place.size() - 1, size_t(std::max(0.0, at * daw.rate / 1000)))]; };
		std::vector<size_t> blockAt; // a sample's block
		std::vector<bool> settles(x.size()); // the milliseconds it takes to a new tempo
		for (size_t k = 0; k < daw.blocks.size(); ++k) {
			const auto at = ms(int64_t(blockAt.size()));
			blockAt.insert(blockAt.end(), size_t(daw.blocks[k].n), k);
			if (k > 0 && daw.blocks[k].bpm != daw.blocks[k - 1].bpm)
				for (size_t i = size_t(at); i < std::min(settles.size(), size_t(at + pattern.settles * 60000 / daw.blocks[k].bpm)); ++i)
					settles[i] = true;
		}
		juce::StringArray off;
		int stretches = 0, shorts = 0, silent = 0;
		double worst = 0, least = 1;
		for (size_t c = 0; c < truth.came.size(); ++c) {
			const auto &came = truth.came[c];
			const double from = ms(came.from), to = ms(came.to);
			const auto &told = daw.blocks[blockAt[size_t(came.from)]];
			const auto what = juce::String(came.play ? "Play" : came.wrap ? "loop" : "jump") + " to " + juce::String(came.at, 3) + " (" + juce::String(from / 1000, 2) + " s, " + juce::String(told.bpm, 1) + " BPM" +
			                  (told.offline ? ", export" : "") + ")";
			if (to - from < 700) {
				if (came.wrap && to - from > 400) {
					if (all && *std::max_element(x.begin() + size_t(from), x.begin() + size_t(to)) < 0.05 * loudest)
						std::printf("        %s: silent for %.0f ms\n", what.toRawUTF8(), to - from);
					++shorts;
					silent += *std::max_element(x.begin() + size_t(from), x.begin() + size_t(to)) < 0.05 * loudest ? 1 : 0;
				}
				continue;
			}
			// the pattern's step 1: for one that starts on bar lines the first of them, else the first 16th, and any step from there
			const double bar = 4.0 * told.num / told.den, late = 5.0 / 24;
			double one = std::ceil((came.at - late - told.bar) / bar - 1e-9) * bar + told.bar;
			const bool inLoop = told.looping && told.to && !told.offline;
			const bool first = came.play && pattern.restarts && pattern.song == 0 && (c == 0 || ms(came.from - truth.came[c - 1].to) > 100); // Play starts it at its step 1 (after a shorter stop the unit may still run)
			const bool onBars = pattern.onBars && !(inLoop && std::ceil((*told.from - late - told.bar) / bar - 1e-9) * bar + told.bar > *told.to - 1e-3); // (a loop with none in it)
			if (!onBars)
				one = std::ceil((came.at - late) * 4 - 1e-9) / 4;
			const auto expected = [&](double at, int step) { // the reference at a millisecond of the recording
				const double place = placeAt(at), again = std::ceil((one - told.bar) / bar - 1e-9) * bar + told.bar; // (the next bar line)
				const double q = pattern.toBars && place >= again ? place - again : place - one - step * 0.25;
				if (place < one - 0.02)
					return 0.0;
				const double k = (q - std::floor(q / 8) * 8) * 500;
				return ref[size_t(k) % ref.size()];
			};
			const auto fit = [&](double at, double length, int step, int reach, int by) {
				std::vector<double> want;
				const auto counts = [&](int i) { return !settles[std::min(settles.size() - 1, size_t(at + i))]; };
				for (int i = 0; i < int(length); ++i)
					want.push_back(counts(i) ? expected(at + i, step) : 0);
				Fit best;
				double rr = 0;
				for (const double v : want)
					rr += v * v;
				for (int k = 0; k <= 2 * reach / by; ++k) {
					const int l = (k % 2 == 0 ? k / 2 : -(k + 1) / 2) * by;
					double rx = 0, xx = 0;
					for (int i = 0; i < int(length); ++i)
						if (const int64_t p = int64_t(at) + i + l; counts(i) && p >= 0 && p < int64_t(x.size()))
							rx += want[size_t(i)] * x[size_t(p)], xx += x[size_t(p)] * x[size_t(p)];
					if (const double m = rx / std::sqrt(rr * xx + 1e-30); m > best.match + 0.005)
						best = {double(l), m};
				}
				return std::pair(best, std::sqrt(rr));
			};
			const double begins = from + std::max(0.0, (one - came.at) * 60000 / told.bpm) + (came.play || came.wrap ? 0 : 250), length = std::min(1500.0, to - begins);
			if (length < 600)
				continue;
			const int reach = juce::roundToInt(0.125 * 60000 / told.bpm);
			int step = 0;
			double top = -1, asOne = 0;
			for (int k = 0; k < juce::roundToInt(pattern.beats * 4); ++k)
				if (const double m = fit(begins, length, k, reach, 2).first.match; m > top && (k == 0 || !onBars || asOne < 0.7)) // (a pattern can nearly repeat itself)
					top = m, step = k, asOne = k == 0 ? m : asOne;
			if (first && asOne > top - 0.1) // (nor can the 303's first note tell much)
				step = 0;
			const int steps = juce::roundToInt(pattern.beats * 4), due = pattern.song > 0 ? ((-juce::roundToInt(one * 4)) % steps + steps) % steps : 0;
			const bool wrong = (onBars || first || pattern.song > 0) && step != due;
			++stretches;
			juce::StringArray each;
			bool bad = wrong;
			for (double at = begins; at + length <= to + 1; at += length / 2) {
				const auto [f, much] = fit(at, length, step, reach, 1);
				if (much < 0.3 * loudest)
					continue;
				worst = std::max(worst, std::abs(f.late)), least = std::min(least, f.match);
				if (std::abs(f.late) > kLate || f.match < 0.6) {
					bad = true;
					if (each.size() < 6)
						each.add(juce::String(f.late, 0) + " ms/" + juce::String(f.match, 2) + " at " + juce::String(placeAt(at), 2));
				}
			}
			if (all)
				std::printf("        %s: step %d of %s (match %.2f, step 1's %.2f), %s\n", what.toRawUTF8(), step + 1, onBars ? "bar" : "16ths", top, asOne, each.isEmpty() ? "on time" : each.joinIntoString("; ").toRawUTF8());
			if (bad)
				off.add(what + (wrong ? " from step " + juce::String(step + 1) : juce::String()) + (each.isEmpty() ? "" : " " + each.joinIntoString("; ")));
		}
		// and nothing goes on after a stop
		int after = 0;
		for (size_t k = 0, at = 0; k < daw.blocks.size(); at += size_t(daw.blocks[k].n), ++k)
			if (k > 0 && !daw.blocks[k].playing && daw.blocks[k - 1].playing) {
				const size_t from = size_t(ms(int64_t(at))) + 350, to = std::min(x.size(), from + 350); // (past what is left sounding)
				bool stopped = true;
				for (double t = double(from); t < double(to); ++t)
					stopped = stopped && !truth.on[std::min(truth.on.size() - 1, size_t(t * daw.rate / 1000))];
				if (stopped && from < to && *std::max_element(x.begin() + int64_t(from), x.begin() + int64_t(to)) > 0.3 * loudest)
{
					++after;
					if (all)
						std::printf("        a stop at %.2f s: %.2f of the loudest after it\n", ms(int64_t(at)) / 1000, *std::max_element(x.begin() + int64_t(from), x.begin() + int64_t(to)) / loudest);
				}
			}
		if (silent > 0)
			off.add(juce::String(silent) + " of " + juce::String(shorts) + " short times round silent");
		if (after > 0 && !pattern.playsOn)
			off.add("plays on after " + juce::String(after) + " stops");
		check(off.isEmpty(), juce::String(daw.name) + ": " + juce::String(stretches) + " times it came in or went round, " + juce::String(worst, 0) + " ms off at most, match " + juce::String(least, 2) + " at least" +
		                         (off.isEmpty() ? "" : ": " + off.joinIntoString("; ")));
	}
	check(r.finite, "every sample a number");
	takenMeanwhile(r);
#endif
}

// Every readout typed back in gives itself: typed text is read on the scale the readout shows, so a
// parameter whose text isn't its raw value needs a withValueFromStringFunction inverting it. (A typed 5
// sent knobs to their top on the SP-12, Drumulator, Bass Station Rack, SH-101, 808 and 606.)
void testTypedValues()
{
	heading("Readouts typed back");
	Rig r;
	if (noRoms(r))
		return;
	int texts = 0;
	juce::StringArray bad;
	for (auto *q : r.p.machineProcessor()->getParameters())
		for (int k = 0; k <= 10; ++k, ++texts) {
			const auto shown = q->getText(q->getValueForText(q->getText(float(k) / 10, 64)), 64), first = q->getText(float(k) / 10, 64);
			if (shown != first && !bad.contains(q->getName(40), false))
				bad.add(q->getName(40)), std::printf("      %s: \"%s\" typed gives \"%s\"\n", q->getName(40).toRawUTF8(), first.toRawUTF8(), shown.toRawUTF8());
		}
	check(bad.isEmpty(), bad.isEmpty() ? juce::String(texts) + " readouts typed back give themselves" : "readouts typed back give something else: " + bad.joinIntoString(", "));
}

// A firmware that boots on its own thread is waited for in an offline render, or the render starts
// silent (al-fx-quad2 in lemus-render); an instrument's note is in testSysExAtPlay. And it runs at the
// newest rate if the host changed that during the boot, with that rate's latency (al-fx-quad,
// al-fx-quadgt, al-fx-quad2).
void testBoot()
{
	heading("A new instance");
	struct Heard {
		int latency = 0;
		float early = 0, late = 0;
		double crossings = 0; // a second
	};
	auto heard = [](std::initializer_list<double> rates) {
		LemusProcessor p;
		Heard h;
		if (p.machine() == nullptr)
			return h;
		for (const double rate : rates) {
			p.setRateAndBufferSizeDetails(rate, 512);
			p.prepareToPlay(rate, 512);
		}
		p.setNonRealtime(true);
		const double rate = *(rates.end() - 1);
		const auto in = testSignal(int(rate) + 512);
		juce::AudioBuffer<float> b(std::max({2, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()}), 512);
		juce::MidiBuffer midi;
		float last = 0;
		for (int64_t at = 0; at < int64_t(8 * rate); at += 512) {
			b.clear();
			midi.clear();
			const double t = double(at) / rate;
			const bool early = t >= 3.2 && t < 4.2, late = t >= 6.2 && t < 7.2; // (the 909's power-on takes 2.5 s)
			if (LemusProcessor::kInstrument) {
				for (const double note : {3.2, 6.2})
					for (const int channel : {1, 10}) {
						if (t >= note && t - 512 / rate < note)
							midi.addEvent(juce::MidiMessage::noteOn(channel, 48, uint8_t(100)), 0);
						if (t >= note + 0.6 && t - 512 / rate < note + 0.6)
							midi.addEvent(juce::MidiMessage::noteOff(channel, 48), 0);
					}
			} else if (early || late)
				for (int c = 0; c < std::min(2, p.getTotalNumInputChannels()); ++c)
					b.copyFrom(c, 0, in, c, int(at % int64_t(rate)), 512);
			p.processBlock(b, midi);
			for (int i = 0; i < 512; ++i) {
				const float v = b.getSample(0, i);
				if (early)
					h.early = std::max(h.early, std::abs(v));
				if (late) {
					h.late = std::max(h.late, std::abs(v));
					h.crossings += (v > 0) != (last > 0) ? 1 : 0;
				}
				last = v;
			}
		}
		h.latency = p.getLatencySamples();
		return h;
	};
	auto once = heard({96000}), twice = heard({48000, 96000});
	auto off = [&] { return std::abs(twice.crossings / std::max(1.0, once.crossings) - 1); };
	// Oscillators that start anywhere in their cycle (ro-poly-j8) add up to another wave each time, its zero
	// crossings a third off now and then; at the wrong rate they are half or double every time.
	for (int again = 0; again < 3 && off() >= 0.25; ++again)
		once = heard({96000}), twice = heard({48000, 96000});
	if (once.late == 0 && once.latency == 0 && once.early == 0) {
		skip(s_test, kNoRoms);
		return;
	}
	check(once.late > 0.003f && once.early > 0.3f * once.late, "an offline render has its sound from the start (peak " + juce::String(once.early, 3) + ", later " + juce::String(once.late, 3) + ")");
	check(twice.latency == once.latency && twice.late > 0.3f * once.late && off() < 0.25,
	      "the host's rate changed as it starts: it plays at the new one (latency " + juce::String(twice.latency) + " and " + juce::String(once.latency) + " samples, zero crossings " +
	          juce::String(twice.crossings, 0) + " and " + juce::String(once.crossings, 0) + ")");
}

// A host hands over MIDI as fast as it likes and the emulated cable takes a byte every 320 us, no
// slower: a board that leaves an idle bit after each byte, or offers a slot only where the CPU has run,
// plays every note late (ro-drums-707 by 10 %, ya-drums-30 4 %, ka-digital-5m half speed). And the queue before
// it holds a whole .syx file, or the rest is dropped (ka-drums-100 held 1 KB, ya-drums-30 8 KB). So a note behind 3,000
// bytes, and one behind 63,000, come when the cable has carried them. (Controllers on another channel:
// SysEx that isn't the unit's own is left out before the cable, testSysExAtPlay.)
void testMidiCable()
{
	if (!LemusProcessor::kInstrument)
		return; // an effect has no note to time: its own test does this with its firmware
	heading("MIDI IN at the cable's speed");
	Rig r;
	if (noRoms(r))
		return;
	r.settle();
	const float top = r.playSomething(r.channel);
	// the note's start after `bytes` of controllers in the same block, s
	auto onset = [&](int bytes) {
		for (int k = 0; k < 10; ++k) { // the last note gone
			const auto x = r.run(1.0);
			if (std::abs(*std::max_element(x.begin(), x.end(), [](float a, float b) { return std::abs(a) < std::abs(b); })) < 0.03f * top)
				break;
		}
		const auto x = r.run(bytes * 0.00032 * 1.3 + 1.0, [&](int at) {
			if (at != 0)
				return;
			for (int k = 0; k < bytes / 3; ++k)
				r.midi.addEvent(juce::MidiMessage::controllerEvent(15 + k % 2, 3, k & 127), 0); // (never the same status twice: no running status)
			r.midi.addEvent(juce::MidiMessage::noteOn(r.channel, 48, uint8_t(100)), 0);
		});
		r.run(0.01, [&](int at) { r.add(at, 0, juce::MidiMessage::noteOff(r.channel, 48)); });
		for (size_t i = 0; i < x.size(); ++i)
			if (std::abs(x[i]) > 0.1f * top)
				return double(i) / kRate;
		return -1.0;
	};
	const double alone = onset(0), some = onset(3000), cable = 3000 * 0.00032;
	check(alone >= 0, "a note sounds");
	if (some >= 0 && some - alone < 0.2 * cable) {
		std::printf("      (its notes don't go through a MIDI cable: %.1f ms behind 3,000 bytes)\n", (some - alone) * 1000);
		return;
	}
	check(some >= 0 && std::abs(some - alone - cable) < 0.03 * cable, "a note behind 3,000 bytes of MIDI comes " + juce::String((some - alone) * 1000, 0) + " ms later (the cable's " + juce::String(cable * 1000, 0) + ")");
	const double all = onset(63000), long1 = 63000 * 0.00032;
	check(all >= 0 && std::abs(all - alone - long1) < 0.03 * long1, "and one behind 63,000 bytes " + juce::String(all - alone, 2) + " s later (the cable's " + juce::String(long1, 2) + ")");
}

// The bytes of a unit's MIDI OUT made into messages (host/MidiOut.h; a machine with MIDI OUT uses it): a clock
// between a note's bytes goes out on its own and the note stays whole (eight plugins sent `90 F8 3C` and made
// up notes from the rest), notes that follow with no status byte of their own come out (the Virus C's
// arpeggiator: only its first did, and it hung), and a message cut short doesn't take the next one with it.
void testMidiOut()
{
	heading("MIDI OUT's messages");
	const std::vector<uint8_t> sent = {0x90, 0xf8, 0x3c, 0x64, 0x3c, 0x00, 0x40, 0xf8, 0x64, 0x90, 0x3e, 0x80, 0x40, 0x00,
	                                   0xf0, 0x40, 0xf8, 0x01, 0xf7, 0x3c, 0xc0, 0x05, 0xb0, 0x07, 0x64};
	const std::vector<std::vector<uint8_t>> want = {{0xf8}, {0x90, 0x3c, 0x64}, {0x90, 0x3c, 0x00}, {0xf8}, {0x90, 0x40, 0x64}, {0x80, 0x40, 0x00},
	                                                {0xf8}, {0xf0, 0x40, 0x01, 0xf7}, {0xc0, 0x05}, {0xb0, 0x07, 0x64}};
	bool same = true;
	for (const size_t piece : {size_t(1), size_t(2), size_t(5), sent.size()}) { // however the blocks cut it
		lemus::MidiOut out;
		std::vector<std::vector<uint8_t>> got;
		for (size_t at = 0; at < sent.size(); at += piece) {
			juce::MidiBuffer midi;
			out.add(sent.data() + at, std::min(piece, sent.size() - at), midi);
			for (const auto m : midi)
				got.emplace_back(m.data, m.data + m.numBytes);
		}
		same = same && got == want;
	}
	check(same, "clocks inside notes and SysEx, running status and a message cut short: every message comes out whole");
	{
		std::vector<uint8_t> longest(65535, uint8_t(0x01)), longer(65536, uint8_t(0x01)); // the most a juce::MidiBuffer takes, and one more
		longest.front() = longer.front() = 0xf0;
		longest.back() = longer.back() = 0xf7;
		lemus::MidiOut out;
		juce::MidiBuffer midi;
		out.add(longest.data(), longest.size(), midi);
		out.add(longer.data(), longer.size(), midi);
		const auto first = midi.cbegin();
		check(midi.getNumEvents() == 1 && std::equal(longest.begin(), longest.end(), (*first).data, (*first).data + (*first).numBytes),
		      "a SysEx of 65,535 bytes comes out whole, a longer one not at all");
	}
	if (!LEMUS_MIDI_OUT)
		return;

	// the machine's own path from those bytes to the DAW (five had a parser of their own, with other faults)
	Rig r;
	if (noRoms(r))
		return;
	r.settle();
	const auto hands = handsOn(*r.p.machineProcessor());
	if (!hands.midiOut)
		return check(false, "its machines/" + kId + "/tests/hands.cpp says how its MIDI OUT is reached");
	using Messages = std::vector<std::vector<uint8_t>>;
	auto through = [&](const std::vector<uint8_t> &bytes) {
		juce::MidiBuffer midi;
		hands.midiOut(bytes.data(), bytes.size(), midi);
		Messages got;
		for (const auto m : midi)
			got.emplace_back(m.data, m.data + m.numBytes);
		return got;
	};
	through({0xf7}); // whatever the unit was sending
	const auto first = through({0x90, 0x3c, 0x64, 0xf0, 0x40, 0xf8}), rest = through({0x01, 0xf7, 0x3e, 0x64});
	// (a machine whose own transport stays in it keeps the clock to itself)
	check(first == Messages{{0x90, 0x3c, 0x64}, {0xf8}} || first == Messages{{0x90, 0x3c, 0x64}}, "its own: a clock inside a SysEx goes out as it comes, or not at all");
	const bool keepsSysex = kId == "tr909"; // ro-drums-909 alone sends none on
	check(rest == (keepsSysex ? Messages{} : Messages{{0xf0, 0x40, 0x01, 0xf7}}), keepsSysex ? "it keeps SysEx to itself, and data after it is no note" : "the SysEx comes out whole, and data after it is no note");
	const auto cut = through({0xf0, 0x40, 0x01, 0x90, 0x3c, 0x64});
	check(cut == Messages{{0x90, 0x3c, 0x64}}, "a SysEx cut short by a note is dropped, the note isn't");
	if (!hands.power)
		return;
	through({0xf0, 0x40, 0x01});
	hands.power(false);
	r.run(0.1);
	hands.power(true);
	r.run(0.1);
	const auto after = through({0x02, 0xf7, 0x90, 0x3c, 0x64});
	const bool sysex = std::any_of(after.begin(), after.end(), [](const auto &m) { return m[0] == 0xf0; });
	check(!sysex && !after.empty() && after.back() == std::vector<uint8_t>{0x90, 0x3c, 0x64}, "a SysEx that POWER cut off is dropped");
}

// Moving the mouse over the panel redraws it when the control under it changes, not at every move: the
// view compares the hover with the last one before repaint() (al-fx-quad, al-fx-quadgt, al-drums-16/16b: a user's
// report of high CPU while the mouse moves, 2026-12-22; 15 more did it when this was written, 2026-12-24).
void testMouseMoves()
{
	heading("The mouse over the panel");
	LemusProcessor p;
	if (p.machine() == nullptr) {
		skip(s_test, kNoRoms);
		return;
	}
	struct Spy : juce::CachedComponentImage {
		int n = 0;
		void paint(juce::Graphics &) override {}
		bool invalidateAll() override { return ++n, false; }
		bool invalidate(const juce::Rectangle<int> &) override { return ++n, false; }
		void releaseResources() override {}
	};
	std::unique_ptr<LemusEditor> e(dynamic_cast<LemusEditor *>(p.createEditorIfNeeded()));
	auto *view = e != nullptr ? e->machineEditor() : nullptr;
	if (view == nullptr)
		return check(false, "it has a panel");
	e->setVisible(true);
	auto *spy = new Spy; // the view's
	view->setCachedComponentImage(spy);
	auto event = [&](juce::Component *c, juce::Point<int> at) {
		const auto here = c->getLocalPoint(view, at).toFloat();
		return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), here, juce::ModifierKeys(), juce::MouseInputSource::defaultPressure,
		                        juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
		                        juce::MouseInputSource::defaultTiltY, c, c, juce::Time::getCurrentTime(), here, juce::Time::getCurrentTime(), 0, false);
	};
	juce::Component *under = nullptr;
	int moves = 0;
	for (int k = 1; k < 20; ++k)
		for (int x = 0; x < view->getWidth(); ++x, ++moves) {
			const juce::Point<int> at(x, k * view->getHeight() / 20);
			auto *c = view->getComponentAt(at);
			if (c != under) {
				if (under != nullptr)
					under->mouseExit(event(under, at));
				if (c != nullptr)
					c->mouseEnter(event(c, at));
				under = c;
			}
			if (c != nullptr)
				c->mouseMove(event(c, at));
		}
	const int redraws = spy->n;
	view->setCachedComponentImage(nullptr);
	check(redraws * 10 < moves, "the mouse over it redraws it " + juce::String(redraws) + " times in " + juce::String(moves) + " moves");
}

// An artwork pack's marks count whether their file paints them or not, as only the outline is used: with no fill
// and no stroke, in a group or a layer that is switched off. (JUCE 9's SVG reader leaves those out: packs that had
// drawn their marks lost them.)
void testArtworkMarks()
{
	heading("An artwork pack's marks");
	const juce::String svg = R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 200 100"><style>.none{fill:none} .off{display:none}</style>
<rect id="plain" x="10" y="10" width="20" height="10"/><rect id="nofill" x="40" y="10" width="20" height="10" fill="none"/>
<rect id="class" class="none" x="70" y="10" width="20" height="10"/><g fill="none"><rect id="inherits" x="100" y="10" width="20" height="10"/></g>
<g id="layer" style="display:none"><rect id="in" x="10" y="40" width="20" height="10"/></g><g class="off"><rect id="hidden" x="40" y="40" width="20" height="10"/></g>
<rect id="invisible" visibility="hidden" x="70" y="40" width="20" height="10"/><rect id="clear" opacity="0" x="100" y="40" width="20" height="10"/>
<rect id="stroked" fill="none" stroke="#000" stroke-width="2" x="10" y="70" width="20" height="10"/></svg>)";
	const juce::MemoryBlock pack(svg.toRawUTF8(), svg.getNumBytesAsUTF8());
	const auto artwork = lemus::Artwork::parse(&pack);
	juce::StringArray lost;
	const std::vector<std::pair<const char *, juce::Rectangle<float>>> want = {
		{"plain", {10, 10, 20, 10}}, {"nofill", {40, 10, 20, 10}}, {"class", {70, 10, 20, 10}}, {"inherits", {100, 10, 20, 10}}, {"layer", {10, 40, 20, 10}},
		{"in", {10, 40, 20, 10}}, {"hidden", {40, 40, 20, 10}}, {"invisible", {70, 40, 20, 10}}, {"clear", {100, 40, 20, 10}}, {"stroked", {9, 69, 22, 12}}};
	for (const auto &[id, bounds] : want) {
		const auto *mark = artwork.find(id);
		const auto has = mark != nullptr ? mark->outline.getBounds() : juce::Rectangle<float>();
		if (std::abs(has.getX() - bounds.getX()) + std::abs(has.getY() - bounds.getY()) + std::abs(has.getRight() - bounds.getRight()) + std::abs(has.getBottom() - bounds.getBottom()) > 0.05f)
			lost.add(id);
	}
	check(lost.isEmpty() && artwork.marks().size() == want.size(), lost.isEmpty() ? "all " + juce::String(int(want.size())) + " are there, painted or not" : "lost: " + lost.joinIntoString(", "));
}

std::filesystem::path fsPath(const juce::File &f)
{
#if JUCE_WINDOWS
	return std::filesystem::path(f.getFullPathName().toWideCharPointer());
#else
	return std::filesystem::path(f.getFullPathName().toRawUTF8());
#endif
}

// A big ROM folder (a whole ROM set, a drive, a cloud folder) doesn't slow a start: what a start looks through
// for the machine (its ROMs, its artwork pack, its places' files, the blank pack) lists the folder by name. JUCE's
// walk asked the system about every file several times: 1.9 s for 100,000 files on this Mac, twice a start for
// the Pro-One, 15 s for a user (card #19). Here, none of the files is the machine's, so every search goes through
// all of them, and the limit is set by how long listing the folder with each file's size (what the ROM search
// needs at least) takes on this system right now. Every kind of search is timed too, for a made-up machine,
// since some machines search for nothing.
void testBigRomFolder()
{
	heading("A ROM folder of 10,000 other files");
	const auto *info = findMachine(kId);
	{
		const RomFolder folder;
		for (int d = 0; d < 20; ++d)
			for (int f = 0; f < 500; ++f)
				folder.dir.getChildFile("set" + juce::String(d)).getChildFile("file" + juce::String(f) + ".bin").create();
		auto best = [](const std::function<void()> &run) {
			double ms = 1e9;
			for (int i = 0; i < 3; ++i) {
				const auto t0 = juce::Time::getMillisecondCounterHiRes();
				run();
				ms = std::min(ms, juce::Time::getMillisecondCounterHiRes() - t0);
			}
			return ms;
		};
		size_t listed = 0;
		const double list = best([&] {
			listed = 0;
			std::error_code ec;
			for (std::filesystem::recursive_directory_iterator it(fsPath(folder.dir), ec), end; !ec && it != end; it.increment(ec)) {
				std::error_code fileError;
				if (it->is_regular_file(fileError) && it->file_size(fileError) == 0)
					++listed;
			}
		});
		const double start = best([&] { // as LemusProcessor::createMachine looks
			const auto dir = lemus::romfolder::location(kId);
			std::vector<lemus::RomSpec> missing;
			lemus::romfolder::load(dir, info->roms, &missing);
			const auto art = lemus::romfolder::findAllArtwork(dir, info->artwork);
			if (!info->artwork.places.empty())
				lemus::romfolder::removeBlankArtwork(dir, info->artwork);
			else if (art.pack.data.isEmpty())
				lemus::romfolder::installBlankArtwork(dir, info->artwork);
		});
		lemus::RomSpec rom;
		rom.name = "lemustest.bin";
		rom.size = 3;
		rom.sha1 = juce::String::repeatedString("0", 40);
		lemus::ArtworkSpec places;
		places.name = "lemustest.svg";
		places.plugin = "lemustest-plugin";
		places.places = {{"maker", "maker", "Maker", 10, 5}};
		lemus::ArtworkSpec pack;
		pack.name = "lemustest-pack.svg";
		pack.blank = "<svg xmlns=\"http://www.w3.org/2000/svg\"/>";
		const double every = best([&] {
			const auto dir = lemus::romfolder::location(kId);
			std::vector<lemus::RomSpec> missing;
			lemus::romfolder::load(dir, {rom}, &missing);
			lemus::romfolder::findAllArtwork(dir, places);
			lemus::romfolder::installBlankArtwork(dir, pack);
			lemus::romfolder::removeBlankArtwork(dir, pack);
		});
		const double limit = 10 * list + 50;
		const auto took = " (listing it with each file's size: " + juce::String(list, 1) + " ms; limit 10 times that, plus 50 ms)";
		check(listed == 10000 && start < limit, "a start looks through it in " + juce::String(start, 1) + " ms" + took);
		check(every < limit, "a missing ROM, the places' files, the pack and the blank pack, all looked for: " + juce::String(every, 1) + " ms" + took);
	}
	lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms")); // (as testShared set it)
}

// Where the ROM folder's walk could part from JUCE's (card #19, reviews 1 and 2): what isn't a folder counts as
// there by its name, as JUCE's walk had it, so the blank pack never goes over a user's link to a pack that's gone,
// nor over a pipe; only plain files are read, so a pipe (or a link to one) with an artwork name can't hold a
// start; and on Windows a ROM folder at a drive's root, which JUCE keeps as "D:", is looked through at that
// root, not in the drive's current folder.
void testRomFolderEdges()
{
	heading("A link to a pack that's gone, a pipe, a ROM folder at a drive's root");
	lemus::ArtworkSpec pack;
	pack.name = "lemustest-pack.svg";
	pack.blank = "<svg xmlns=\"http://www.w3.org/2000/svg\"/>";
	{
		const RomFolder folder;
		const auto link = folder.dir.getChildFile(pack.name);
		std::error_code ec;
		std::filesystem::create_symlink(fsPath(folder.dir.getChildFile("gone.svg")), fsPath(link), ec);
#if !JUCE_WINDOWS
		check(!ec, "a link can be made in the ROM folder");
#endif
		if (!ec) { // (on Windows only some users may make links)
			const bool wrote = lemus::romfolder::installBlankArtwork(folder.dir, pack);
			check(!wrote && std::filesystem::is_symlink(fsPath(link), ec), "a link with the pack's name whose target is gone is left as it is");
		}
	}
#if !JUCE_WINDOWS
	{
		const RomFolder folder;
		const auto pipe = folder.dir.getChildFile("pipe"), packPipe = folder.dir.getChildFile(pack.name);
		const bool made = ::mkfifo(pipe.getFullPathName().toRawUTF8(), 0600) == 0 && ::mkfifo(packPipe.getFullPathName().toRawUTF8(), 0600) == 0;
		std::error_code ec;
		std::filesystem::create_symlink(fsPath(pipe), fsPath(folder.dir.getChildFile("lemustest.svg")), ec);
		std::filesystem::create_symlink(fsPath(pipe), fsPath(folder.dir.getChildFile("lemustest-plugin-maker.svg")), ec);
		check(made && !ec, "two pipes, and links to one with the pack's name and a place's file's");
		if (made && !ec) {
			lemus::ArtworkSpec places;
			places.name = "lemustest.svg";
			places.plugin = "lemustest-plugin";
			places.places = {{"maker", "maker", "Maker", 10, 5}};
			const auto done = std::make_shared<std::atomic<bool>>(false);
			std::thread([done, dir = folder.dir, places] {
				lemus::romfolder::findAllArtwork(dir, places);
				*done = true;
			}).detach();
			auto wait = [&](int ms) {
				for (int i = 0; i < ms / 10 && !*done; ++i)
					std::this_thread::sleep_for(std::chrono::milliseconds(10));
			};
			wait(3000);
			check(*done, "the search for the pack and the places' files reads no pipe");
			for (int i = 0; i < 4 && !*done; ++i) { // a writer that leaves at once lets a reader stuck on a pipe go
				for (const auto &p : {pipe, packPipe})
					if (const int fd = ::open(p.getFullPathName().toRawUTF8(), O_WRONLY | O_NONBLOCK); fd >= 0)
						::close(fd);
				wait(500);
			}
			check(!lemus::romfolder::installBlankArtwork(folder.dir, pack), "and the blank pack doesn't go over a pipe with its name");
		}
	}
#else
	{
		const RomFolder folder;
		folder.add("sub/lemustest.bin", juce::MemoryBlock("abc", 3));
		const juce::String svg = R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 10 10"><rect id="maker" width="5" height="5"/></svg>)";
		folder.add(pack.name, juce::MemoryBlock(svg.toRawUTF8(), svg.getNumBytesAsUTF8()));
		auto subst = [](const juce::String &a, const juce::String &b) {
			juce::StringArray command;
			command.add("subst");
			command.add(a);
			command.add(b);
			juce::ChildProcess p;
			return p.start(command) && p.waitForProcessToFinish(10000) && p.getExitCode() == 0;
		};
		juce::Array<juce::File> roots; // every letter in use, a network drive that's offline and a card reader too
		juce::File::findFileSystemRoots(roots);
		juce::String drive;
		for (char c = 'Z'; c >= 'M' && drive.isEmpty(); --c) {
			const auto letter = juce::String::charToString(c) + ":";
			const bool held = std::any_of(roots.begin(), roots.end(), [&](const juce::File &r) { return r.getFullPathName().startsWithIgnoreCase(letter); });
			if (!held && !juce::File(letter + "\\").exists() && subst(letter, folder.dir.getFullPathName()))
				drive = letter;
		}
		const bool made = drive.isNotEmpty();
		check(made, "the folder made a drive (subst " + drive + ")");
		if (made) {
			const juce::File root(drive + "\\"); // JUCE keeps it as "Z:"
			lemus::RomSpec rom;
			rom.name = "lemustest.bin";
			rom.size = 3;
			rom.sha1 = lemus::sha1Hex("abc", 3);
			std::vector<lemus::RomSpec> missing;
			const auto roms = lemus::romfolder::load(root, {rom}, &missing);
			const auto art = lemus::romfolder::findArtwork(root, pack);
			check(missing.empty() && roms.where(rom.name) == root.getChildFile("sub").getChildFile(rom.name) && art.where == pack.name,
			      "at " + drive + "\\ its ROM is found in sub\\ and its pack at the root (" + roms.where(rom.name).getFullPathName() + ", " + art.where + ")");
			subst(drive, "/d");
		}
	}
#endif
	lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms")); // (as testShared set it)
}

// A touch screen on Windows plays a panel with several fingers, two pads or a key held while another is pressed,
// in a DAW and in the app: JUCE 9 leaves that off unless the editor or the window asks.
void testMultiTouch()
{
	heading("Several fingers on the panel");
	LemusProcessor p;
	std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditorIfNeeded());
	check(e != nullptr && e->usesWindowsMultiTouch(), "in a DAW: the editor asks for multi-touch");
	juce::DocumentWindow window("app", juce::Colours::black, 0, false);
	juce::Component content; // as the app has it: the editor inside its window's content
	window.setContentNonOwned(&content, false);
	content.addAndMakeVisible(e.get());
	check(window.isUsingWindowsMultiTouch(), "in the standalone app: its window has it");
	content.removeAllChildren();
}

void testShared()
{
	lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	lemus::setRomPromptAnswered(kId, true); // kept in memory: the ROM folder is overridden
	countThisThread();
	Watchdog dog;
	Rig::s_dog = &dog;
	testPowerInFirstStart();
	testDeclared();
	testOutputSounds();
	testSwapWhilePlaying();
	testPlace();
	testSaveLock();
	testHeldSession();
	testApp();
	testTypedValues();
	testBoot();
	testMidiCable();
	testMidiOut();
	testMouseMoves();
	testMultiTouch();
	testArtworkMarks();
	testBigRomFolder();
	testRomFolderEdges();
	testAudioThreadMemory();
	testStartMemory();
	testFifo();
	testSync();
	testRecordings();
	testTinyInput();
	testInputOnly();
	testBadNumbers(); // last: a hang ends the program
	Rig::s_dog = nullptr;
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const juce::StringArray args(argv + 1, argc - 1);
	g_noSkips = args.contains("--no-skips");
	if (args.contains("--daws")) {
		countThisThread();
		lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
		lemus::setRomPromptAnswered(kId, true);
		testRecordings();
		finish();
		return g_failures == 0 ? 0 : 1;
	}
	if (args.contains("--shared")) { // the tests every machine runs, alone
		testShared();
		finish();
		return g_failures == 0 ? 0 : 1;
	}
	if (argc >= 3 && juce::String(argv[1]) == "--snapshot") {
		juce::StringArray opts;
		for (int i = 3; i < argc; ++i)
			opts.add(argv[i]);
		return snapshot(kId, argv[2], opts.contains("about") ? "about" : opts.contains("addrom") ? "addrom" : opts.contains("roms") ? "roms" : opts.contains("state") ? "state" : opts.contains("prompt") ? "prompt" : opts.contains("service") ? "service" : "",
		                opts.contains("noroms"), opts.contains("noart"), opts.contains("2x") ? 2.0f : 1.0f);
	}
	testMachine();
	testRomTexts();
	testOutputs();
	testOutputsWritten();
	testSessions();
	testSysExAtPlay();      // it and the next two point the ROM folder at the private one
	testHostStopped();
	testCloseWithCallOut();
	testShared();
	finish();
	return g_failures == 0 ? 0 : 1;
}
