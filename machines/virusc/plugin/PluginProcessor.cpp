#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>

namespace {
// MAME's names for the knobs, in its order (ADC channel * 4 + multiplexer). docs/firmware.md.
const char *const kKnobNames[virusc::kKnobs] = {
	"LFOs Rate", "Effects Send", "Master Volume", "Osc Shape", "Effects Delay Time", "Effects Intensity", "Effects Type Mix", "Effects Feedback",
	"Mix Osc Bal", "Soft Knob 1", "Soft Knob 2", "Mix Sub Osc", "Osc Wave", "Osc Detune", "Osc FM Amount", "Osc Semitone",
	"Amp Attack", "Filters Attack", "Filters Cutoff 2", "Amp Decay", "Mix Osc Vol", "Filters Cutoff", "Mix Noise", "Mix Ring Mod",
	"Filters Release", "Filters Balance", "Amp Sustain", "Amp Release", "Filters Decay", "Filters Sustain", "Filters Resonance", "Filters Env Amount"};

juce::String knobId(int i) { return "knob" + juce::String(i); }

constexpr float kSilence = 1e-6f;              // -120 dB
constexpr int kDacFlush = 64;                  // frames of muted DACs that flush the resamplers (2 x 25 taps)
constexpr int kSleepFrames = int(virusc::kSampleRate / 10);

// SYNC (docs/improvements.md, "SYNC"). The firmware works out the arpeggiator's steps between two clocks ahead of time:
// where a chord changes on a step, clocks sent with the notes had it play the last chord's next note too, at 46 of 48
// changes; 6 ms after them, at 2.
constexpr double kClockLate = 0.006;
constexpr int kClocksToLearn = 24;  // it has a tempo within 1 % from 24 clocks; with none before Play, two beats up to 25 ms off
constexpr int kHoldBytes = 8;      // 2.6 ms: from 6, a key that comes with a Start no longer plays its first step twice
// A note sounds 8.6 ms after its message, a step 8.5 ms after its clock: the latency told is halfway between the two.
constexpr double kSyncLatency = 0.0086 + kClockLate / 2;
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout VirusCProcessor::layout()
{
	juce::AudioProcessorValueTreeState::ParameterLayout l;
	for (int i = 0; i < virusc::kKnobs; ++i)
		l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID(knobId(i), 1), kKnobNames[i], 0, 127, i == 2 ? 127 : 64));
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kSyncId, 1), "Sync", true));
	return l;
}

VirusCProcessor::VirusCProcessor(const juce::MemoryBlock *rom, lemus::Artwork artwork)
	: AudioProcessor(BusesProperties()
	                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)
	                     .withOutput("OUT 2", juce::AudioChannelSet::stereo(), false)
	                     .withOutput("OUT 3", juce::AudioChannelSet::stereo(), false)
	                     .withInput("Input", juce::AudioChannelSet::stereo(), false)),
	  m_artwork(std::move(artwork)), m_params(*this, nullptr, "virusc", layout())
{
	if (rom != nullptr)
		m_rom = *rom;
	for (int i = 0; i < virusc::kKnobs; ++i) {
		m_knobParams[size_t(i)] = m_params.getRawParameterValue(knobId(i));
		m_knobSent[size_t(i)] = i == 2 ? 127 : 64;
	}
	m_sync = m_params.getRawParameterValue(kSyncId);
	startTimerHz(10);
	startBoot({});
}

VirusCProcessor::~VirusCProcessor()
{
	stopTimer();
	stopBoot();
}

void VirusCProcessor::timerCallback() { setLatencySamples(synced() ? juce::roundToInt(kSyncLatency * m_rate) : 0); }

void VirusCProcessor::setPowered(bool on)
{
	if (on == m_powered)
		return;
	if (!on) {
		stopBoot();
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		// on, or switched on and booting (the board is the unit): what the battery and the flash hold now
		if (m_machine != nullptr && (m_ready.load(std::memory_order_acquire) || m_live.load(std::memory_order_acquire))) {
			m_offRam = m_machine->ram();
			m_offFlash = m_machine->flashChanges();
		} else { // a load still booting: what it was booting with
			m_offRam = m_bootRam;
			m_offFlash = m_bootFlash;
		}
		m_ready = false;
		m_live = false;
		m_liveShown = false;
		m_powered = false;
		m_midiOut.reset(); // a message half sent went with the power
		return;
	}
	m_powered = true;
	startPowerOn();
}

void VirusCProcessor::stopBoot()
{
	m_cancelBoot = true;
	if (m_boot.joinable())
		m_boot.join();
	m_cancelBoot = false;
	m_livePacing = false;
}

// The firmware from reset, as fast as it runs, until it listens to MIDI, has shown its first patch and played the
// warm-up chord (Machine::warmUp). A board with another's DSP engine checks the code it kept once the firmware has
// booted the DSP, and settles it once ready. Returns false if cancelled.
bool VirusCProcessor::bootBoard(virusc::Machine &m, bool keptCode)
{
	const uint64_t limit = uint64_t(60 * virusc::kSampleRate);
	while (!m_cancelBoot && m.frames() < limit && !(m.mcu().scon() & 0x10))
		m.runFrame();
	if (keptCode)
		m.keptCodeChecked();
	// the firmware loads and shows its first patch just after it opens the UART
	for (int i = 0; i < int(virusc::kSampleRate / 2) && !m_cancelBoot; ++i)
		m.runFrame();
	if (!m_cancelBoot)
		m.warmUp();
	if (keptCode && !m_cancelBoot)
		m.keptCodeSettled();
	return !m_cancelBoot;
}

std::unique_ptr<virusc::Machine> VirusCProcessor::newBoard(const std::vector<uint8_t> &ram, const std::vector<uint8_t> &flash) const
{
	auto machine = std::make_unique<virusc::Machine>();
	if (!machine->setRom(static_cast<const uint8_t *>(m_rom.getData()), m_rom.getSize()))
		return nullptr;
	if (ram.size() == machine->ram().size())
		machine->ram() = ram;
	// the flash's sectors the firmware wrote (STORE TO FLASH), over the ROM as it was loaded
	machine->setFlashChanges(flash);
	return machine;
}

// The DSP engine a board boots with: `engine`, the last board's, with the code its recompiler has compiled, once it
// has rehearsed. An instance's first boot rehearses first, unheard, on a board that is then thrown away
// (Machine::rehearse): so knob moves and notes compile nothing on the audio thread.
virusc::Machine *VirusCProcessor::rehearsedEngine(virusc::Machine *engine, std::unique_ptr<virusc::Machine> &rehearsal,
                                                  const std::vector<uint8_t> &ram, const std::vector<uint8_t> &flash)
{
	if (engine != nullptr && engine->rehearsed())
		return engine;
	rehearsal = newBoard(ram, flash);
	const bool kept = engine != nullptr && engine->hasDsp();
	if (kept)
		rehearsal->powerOn(*engine);
	else
		rehearsal->powerOn();
	if (bootBoard(*rehearsal, kept))
		rehearsal->rehearse(&m_cancelBoot);
	return rehearsal.get();
}

// A load: the firmware from reset, as fast as it runs, until it listens to MIDI, with the last board's DSP engine
// (rehearsedEngine). The board plays sample for sample what one with a new engine would (docs/firmware.md, "The
// recompiler at run time"). VIRUSC_COLD_BOOT=1: a new engine every boot and no rehearsal, as before (for
// comparisons).
void VirusCProcessor::startBoot(const std::vector<uint8_t> &ram, const std::vector<uint8_t> &flash)
{
	stopBoot();
	m_bootRam = ram;
	m_bootFlash = flash;
	{
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		m_ready = false;
		m_live = false;
		m_liveShown = false;
	}
	auto machine = newBoard(ram, flash);
	if (machine == nullptr)
		return;
	auto previous = std::move(m_machine);
	m_machine = std::move(machine);
	m_booting.store(true, std::memory_order_release);
	m_boot = std::thread([this, previous = std::move(previous), ram, flash]() mutable {
		auto &m = *m_machine;
		bool keptCode = false;
		if (std::getenv("VIRUSC_COLD_BOOT") != nullptr)
			m.powerOn();
		else {
			std::unique_ptr<virusc::Machine> rehearsal;
			m.powerOn(*rehearsedEngine(previous.get(), rehearsal, ram, flash));
			keptCode = true;
		}
		if (bootBoard(m, keptCode)) {
			m_newBoard.store(true, std::memory_order_release);
			m_ready.store(true, std::memory_order_release);
		}
		m_booting.store(false, std::memory_order_release);
	});
}

// POWER on: a new board with the battery's RAM, the flash's sectors and the last board's DSP engine, its keys and
// knobs as the panel has them, booted by a worker in real time (powerOnBoot).
void VirusCProcessor::startPowerOn()
{
	stopBoot();
	m_bootRam = m_offRam;
	m_bootFlash = m_offFlash;
	auto board = newBoard(m_bootRam, m_bootFlash);
	if (board == nullptr)
		return;
	{
		// the keys held through the power-on are down from reset; what was pressed and let go while it was off
		// is gone (m_keysDown has it)
		const juce::SpinLock::ScopedLockType lock(m_keysLock);
		for (int row = 0; row < 8; ++row)
			for (int bit = 0; bit < 8; ++bit)
				if (m_keysDown[size_t(row)] & (1 << bit))
					board->setKey(row, bit, true);
		m_keys.clear();
	}
	// the knobs where they are (the audio thread doesn't touch m_knobSent until the board is ready)
	for (int i = 0; i < virusc::kKnobs; ++i) {
		m_knobSent[size_t(i)] = juce::roundToInt(m_knobParams[size_t(i)]->load());
		board->setKnob(i, m_knobSent[size_t(i)]);
	}
	const juce::SpinLock::ScopedLockType lock(m_audioLock);
	m_ready = false;
	resetOutput();
	auto previous = std::move(m_machine);
	m_machine = std::move(board);
	m_liveShown = false;
	m_liveAt = 0;
	m_liveClock = 0;
	m_liveLead = std::numeric_limits<int64_t>::min();
	m_live.store(true, std::memory_order_release);
	m_booting.store(true, std::memory_order_release);
	m_boot = std::thread([this, previous = std::move(previous)]() mutable { powerOnBoot(std::move(previous)); });
}

// POWER's boot, on the worker: the board from reset no further than the audio thread has played since, so never
// ahead of the unit, with the keys and knobs as they move and the display as it goes: blank, OS 6.6 at 3.5 s, VIRUS
// C at 5.0 s, the program at 7.2 s. The DSP loader's polling of the host port, 0.75-4.75 s, costs it most of a core.
// When the firmware opens its UART the worker makes the kept-code checks and hands the board to the audio thread:
// MIDI from then on plays (on the unit a note then sounds at once). No warm-up chord: a power-on has none.
// keptCodeSettled comes with keptCodeChecked here, not 0.5 s later as in a load: the same output either way,
// measured through 14 s of notes, knob sweeps and program changes from the UART's opening, and no compiling.
void VirusCProcessor::powerOnBoot(std::unique_ptr<virusc::Machine> previous)
{
	auto &m = *m_machine;
	bool keptCode = false;
	if (std::getenv("VIRUSC_COLD_BOOT") != nullptr)
		m.powerOn();
	else {
		// the engine before has rehearsed, unless POWER was switched on again during an instance's first boot
		std::unique_ptr<virusc::Machine> rehearsal;
		m.powerOn(*rehearsedEngine(previous.get(), rehearsal, m_bootRam, m_bootFlash));
		keptCode = true;
	}
	previous.reset();
	m_liveClock.store(0, std::memory_order_release);
	m_livePacing.store(true, std::memory_order_release);
	bool open = false;
	constexpr uint64_t kChunk = 1000; // frames between looks at the inputs and the display (21 ms)
	while (!m_cancelBoot) {
		const uint64_t clock = m_liveClock.load(std::memory_order_acquire);
		bootInputs(m);
		const uint64_t until = std::min(clock, m.frames() + kChunk);
		while (m.frames() < until && !open) {
			m.runFrame();
			open = (m.mcu().scon() & 0x10) != 0;
		}
		m_liveLead.store(std::max(m_liveLead.load(std::memory_order_relaxed), int64_t(m.frames()) - int64_t(clock)), std::memory_order_release);
		m_liveAt.store(m.frames(), std::memory_order_release);
		publishDisplay(m);
		m_liveShown.store(true, std::memory_order_release);
		if (open)
			break;
		if (m.frames() >= clock)
			std::this_thread::sleep_for(std::chrono::microseconds(500));
	}
	if (open && !m_cancelBoot) {
		if (keptCode) {
			m.keptCodeChecked();
			m.keptCodeSettled();
		}
		m_livePacing.store(false, std::memory_order_release);
		m_newBoard.store(true, std::memory_order_release);
		m_ready.store(true, std::memory_order_release); // the audio thread's from here
		m_live.store(false, std::memory_order_release);
	}
	m_livePacing.store(false, std::memory_order_release);
	m_booting.store(false, std::memory_order_release);
}

// On the worker during POWER's boot: the keys and knobs as they move, and the RAM for a session saved meanwhile.
// MIDI isn't taken: until the firmware listens, it is lost, as on the unit.
void VirusCProcessor::bootInputs(virusc::Machine &m)
{
	{
		const juce::SpinLock::ScopedLockType lock(m_keysLock);
		for (const auto &k : m_keys)
			m.setKey(k.row, k.bit, k.down);
		m_keys.clear();
	}
	for (int i = 0; i < virusc::kKnobs; ++i) {
		const int v = juce::roundToInt(m_knobParams[size_t(i)]->load());
		if (v != m_knobSent[size_t(i)]) {
			m_knobSent[size_t(i)] = v;
			m.setKnob(i, v);
		}
	}
	if (m_ramAsk.load(std::memory_order_acquire) == 1) {
		m_ramCopy = m.ram();
		m_flashCopy = m.flashChanges();
		m_ramAsk.store(2, std::memory_order_release);
	}
}

// The audio thread's state from the last board, gone at a power-on: the resamplers' and the DACs' (a note's tail
// cut by the switch), sleep, the input.
void VirusCProcessor::resetOutput()
{
	for (auto &r : m_outRes)
		r.reset();
	for (size_t p = 0; p < m_dac.size(); ++p)
		m_dac[p].reset(0x9e3779b97f4a7c15ull * (p + 1));
	m_dacQuiet = m_dacOn ? 0 : kDacFlush;
	m_asleep = false;
	m_silentFrames = 0;
	m_notesHeld = 0;
	m_heldDebt = 0;
	resetInput();
}

void VirusCProcessor::waitForBoot()
{
	if (m_live.load(std::memory_order_acquire))
		return;
	if (m_boot.joinable())
		m_boot.join();
}

bool VirusCProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto offMonoStereo = [](const juce::AudioChannelSet &set) {
		return set.isDisabled() || set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo();
	};
	if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
		return false;
	for (int b = 1; b < layouts.outputBuses.size(); ++b)
		if (!offMonoStereo(layouts.outputBuses.getReference(b)))
			return false;
	for (const auto &set : layouts.inputBuses)
		if (!offMonoStereo(set))
			return false;
	return true;
}

void VirusCProcessor::prepareToPlay(double sampleRate, int)
{
	m_rate = sampleRate;
	for (int pair = 0; pair < virusc::Machine::kOutputs / 2; ++pair)
		m_pairOn[size_t(pair)] = pair == 0 || (pair < getBusCount(false) && getChannelCountOfBus(false, pair) > 0);
	// VIRUSC_NO_DAC=1: the DSP's samples as they are, through a plain resampler (for comparisons)
	m_dacOn = std::getenv("VIRUSC_NO_DAC") == nullptr;
	for (auto &r : m_outRes)
		if (m_dacOn)
			virusc::Dac::filter(r, virusc::kSampleRate, sampleRate);
		else
			r.setup(virusc::kSampleRate, sampleRate);
	for (size_t p = 0; p < m_dac.size(); ++p)
		m_dac[p].reset(0x9e3779b97f4a7c15ull * (p + 1)); // the same noise each time: renders repeat
	m_dacQuiet = m_dacOn ? 0 : kDacFlush;
	for (auto &r : m_inRes)
		r.setup(sampleRate, virusc::kSampleRate);
	resetInput();
	m_tempo.prepare(sampleRate, {kClockLate, kClocksToLearn});
	timerCallback();
}

void VirusCProcessor::resetInput()
{
	for (auto &r : m_inRes)
		r.reset();
	m_inRead = m_inCount = 0;
	m_inPrimed = false;
}

// One frame of the board's jacks through their DACs to the resamplers; with no board, the DSP held at
// silence while asleep. Once every DAC in use has muted and its resampler holds only zeros, the
// output is exactly zero.
void VirusCProcessor::pushDac(const virusc::Machine *m)
{
	bool muted = true;
	for (int p = 0; p < virusc::Machine::kOutputs / 2; ++p) {
		if (!m_pairOn[size_t(p)])
			continue;
		float l = m != nullptr ? m->out(2 * p) : 0.0f, r = m != nullptr ? m->out(2 * p + 1) : 0.0f;
		if (m_dacOn) {
			m_dac[size_t(p)].frame(l, r);
			muted = muted && m_dac[size_t(p)].muted();
		}
		m_outRes[size_t(2 * p)].push(l);
		m_outRes[size_t(2 * p + 1)].push(r);
	}
	m_dacQuiet = muted ? std::min(m_dacQuiet + 1, kDacFlush) : 0;
}

// One sample of the side-chain at the host's rate, to the board's rate.
void VirusCProcessor::pushInput(float left, float right)
{
	m_inRes[0].push(left);
	m_inRes[1].push(right);
	while (!m_inRes[0].needsInput()) {
		const float l = m_inRes[0].pop(), r = m_inRes[1].pop();
		if (m_inCount == kInFifo)
			continue; // the board stopped taking frames (it can't, while awake): drop
		const int at = (m_inRead + m_inCount) % kInFifo;
		m_inFifo[0][size_t(at)] = l;
		m_inFifo[1][size_t(at)] = r;
		++m_inCount;
	}
}

void VirusCProcessor::setKey(int row, int bit, bool down)
{
	const juce::SpinLock::ScopedLockType lock(m_keysLock);
	m_keys.push_back({row, bit, down});
	auto &held = m_keysDown[size_t(row & 7)];
	held = uint8_t(down ? held | (1 << bit) : held & ~(1 << bit));
}

void VirusCProcessor::publishDisplay(virusc::Machine &m)
{
	const juce::SpinLock::ScopedTryLockType lock(m_displayLock);
	if (!lock.isLocked())
		return;
	m.lcd().text(0, m_lcd[0]);
	m.lcd().text(1, m_lcd[1]);
	virusc::Hd44780::State st;
	m.lcd().save(st);
	std::memcpy(m_cgram, st.cgram, sizeof(m_cgram));
	m_lcdOn = st.displayOn != 0;
	m.ledDuty(m_leds);
	m_lfoLeds[0] = m.lfoLed(0);
	m_lfoLeds[1] = m.lfoLed(1);
}

void VirusCProcessor::lcdText(char out[2][17]) const
{
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	std::memcpy(out, m_lcd, sizeof(m_lcd));
}

VirusCProcessor::Lcd VirusCProcessor::lcd() const
{
	Lcd out;
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	std::memcpy(out.text, m_lcd, sizeof(m_lcd));
	std::memcpy(out.cgram, m_cgram, sizeof(m_cgram));
	out.on = m_lcdOn;
	return out;
}

void VirusCProcessor::ledState(float out[virusc::Machine::kLedColumns][virusc::Machine::kLedLines], float lfo[2]) const
{
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	std::memcpy(out, m_leds, sizeof(m_leds));
	lfo[0] = m_lfoLeds[0];
	lfo[1] = m_lfoLeds[1];
}

void VirusCProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	// rendering offline, the host can wait: the firmware's boot first (up to 20 s), so a render of a
	// just-loaded instance doesn't begin in silence (as the SP-12's and the QuadraVerbs')
	if (isNonRealtime())
		for (int i = 0; i < 20000 && m_booting.load(std::memory_order_acquire) && !m_live.load(std::memory_order_acquire) &&
		                !m_ready.load(std::memory_order_acquire);
		     ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
	// POWER's boot: the frames played go to the worker's clock (it runs the board no further). Offline, the worker
	// catches up first (and finishes a rehearsal it had to make), so a render hears the boot a live run does.
	if (m_live.load(std::memory_order_acquire)) {
		if (isNonRealtime())
			for (int i = 0; i < 20000 && m_live.load(std::memory_order_acquire) && !m_livePacing.load(std::memory_order_acquire); ++i)
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
		if (m_livePacing.load(std::memory_order_acquire)) {
			m_liveDebt += n * virusc::kSampleRate / m_rate;
			const auto frames = uint64_t(m_liveDebt);
			m_liveDebt -= double(frames);
			const uint64_t clock = m_liveClock.fetch_add(frames, std::memory_order_acq_rel) + frames;
			if (isNonRealtime())
				for (int i = 0; i < 40000 && m_livePacing.load(std::memory_order_acquire) && m_liveAt.load(std::memory_order_acquire) < clock; ++i)
					std::this_thread::sleep_for(std::chrono::microseconds(500));
		}
	}
	const juce::SpinLock::ScopedTryLockType audio(m_audioLock);
	if (!audio.isLocked() || !m_ready.load(std::memory_order_acquire)) {
		buffer.clear();
		midi.clear();
		return;
	}
	auto &m = *m_machine;

	if (int ask = m_ramAsk.load(std::memory_order_acquire); ask == 1) {
		m_ramCopy = m.ram();
		m_flashCopy = m.flashChanges();
		m_ramAsk.store(2, std::memory_order_release);
	}

	bool wake = false;
	{
		const juce::SpinLock::ScopedTryLockType lock(m_keysLock);
		if (lock.isLocked() && !m_keys.empty()) {
			for (const auto &k : m_keys)
				m.setKey(k.row, k.bit, k.down);
			m_keys.clear();
			wake = true;
		}
	}
	for (int i = 0; i < virusc::kKnobs; ++i) {
		const int v = juce::roundToInt(m_knobParams[size_t(i)]->load());
		if (v != m_knobSent[size_t(i)]) {
			m_knobSent[size_t(i)] = v;
			m.setKnob(i, v);
			wake = true;
		}
	}
	if (!midi.isEmpty())
		wake = true;
	if (wake && m_asleep) {
		m_asleep = false;
		m_silentFrames = 0;
	}

	// The jacks' channels in the buffer: OUT 1 on the main output; OUT 2 and OUT 3 where their buses
	// are on (one channel: the jack's left side). The side-chain shares channels with OUT 1, so each
	// sample is read before it is written.
	float *jack[virusc::Machine::kOutputs]{};
	for (int pair = 0; pair < virusc::Machine::kOutputs / 2; ++pair) {
		if (!m_pairOn[size_t(pair)] || pair >= getBusCount(false))
			continue;
		const int channels = getChannelCountOfBus(false, pair);
		for (int side = 0; side < std::min(channels, 2); ++side) {
			const int ch = getChannelIndexInProcessBlockBuffer(false, pair, side);
			if (ch < buffer.getNumChannels())
				jack[2 * pair + side] = buffer.getWritePointer(ch);
		}
	}
	for (int ch = 0; ch < buffer.getNumChannels(); ++ch) // channels of buses that are off or unlisted
		if (std::find(std::begin(jack), std::end(jack), buffer.getReadPointer(ch)) == std::end(jack) &&
		    !(getTotalNumInputChannels() > ch))
			buffer.clear(ch, 0, n);
	const float *inL = nullptr, *inR = nullptr;
	if (getBusCount(true) > 0 && getChannelCountOfBus(true, 0) > 0) {
		inL = buffer.getReadPointer(getChannelIndexInProcessBlockBuffer(true, 0, 0));
		inR = getChannelCountOfBus(true, 0) > 1 ? buffer.getReadPointer(getChannelIndexInProcessBlockBuffer(true, 0, 1)) : inL;
	}
	if ((inL != nullptr) != m_inputWasOn) {
		resetInput();
		m_inputWasOn = inL != nullptr;
		if (inL == nullptr)
			m.setInput(0, 0);
	}
	if (inL == nullptr)
		m_inputHeard.store(false, std::memory_order_relaxed);
	else if (!m_inputHeard.load(std::memory_order_relaxed))
		for (const float *side : {inL, inR}) {
			const auto range = juce::FloatVectorOperations::findMinAndMax(side, n);
			if (range.getStart() != 0.0f || range.getEnd() != 0.0f) {
				m_inputHeard.store(true, std::memory_order_relaxed);
				break;
			}
		}

	if (m_newBoard.exchange(false))
		m_tempo.restart();
	m_tempo.block(getPlayHead(), n, synced(), isNonRealtime());
	const auto clockIn = [&](uint8_t b) {
		m.midiIn(b);
		m_silentFrames = 0;
		m_asleep = false;
	};

	auto event = midi.begin();
	for (int s = 0; s < n; ++s) {
		if (m_tempo.next(s, clockIn))
			for (int k = 0; k < kHoldBytes; ++k) // a status byte MIDI leaves undefined, which the firmware ignores
				clockIn(0xfd);
		if (inL != nullptr) {
			const float l = inL[s], r = inR[s];
			if (std::abs(l) >= kSilence || std::abs(r) >= kSilence) {
				// the inputs are heard: the DSP runs
				m_silentFrames = 0;
				if (m_asleep) {
					m_asleep = false;
					resetInput();
				}
			}
			if (!m_asleep)
				pushInput(l, r);
		}
		for (; event != midi.end() && (*event).samplePosition <= s; ++event) {
			const auto *data = (*event).data; // (not getMessage(): one of a SysEx takes memory)
			const int size = (*event).numBytes;
			if (synced() && (data[0] == 0xf8 || data[0] == 0xfa || data[0] == 0xfb || data[0] == 0xfc || data[0] == 0xf2))
				continue; // (one clock is enough)
			// System exclusive not Access's (00 20 33, nor a universal identity request) stays out of
			// the firmware: Logic and GarageBand send an instrument a master fine tuning and a MIDI
			// tuning dump (about 420 bytes) at each Play, and at MIDI's 0.32 ms a byte it held the
			// first notes back about 130 ms (RULES.md; tests/plugin.cpp). The firmware ignores them.
			if (data[0] == 0xf0) {
				const auto *s = data + 1;
				const int len = size - 2;
				const bool identity = len == 4 && s[0] == 0x7e && s[2] == 0x06 && s[3] == 0x01;
				if (!identity && !(len >= 3 && s[0] == 0x00 && s[1] == 0x20 && s[2] == 0x33))
					continue;
			}
			for (int b = 0; b < size; ++b)
				m.midiIn(data[b]);
			if (size <= 3) {
				const auto msg = (*event).getMessage();
				if (msg.isNoteOn())
					++m_notesHeld;
				else if (msg.isNoteOff() && m_notesHeld > 0)
					--m_notesHeld;
				else if (msg.isAllNotesOff() || msg.isAllSoundOff())
					m_notesHeld = 0;
			}
			m_silentFrames = 0;
			m_asleep = false;
		}
		if (m_asleep) {
			m_heldDebt += virusc::kSampleRate / m_rate;
			for (; m_heldDebt >= 1.0 && m_asleep; m_heldDebt -= 1.0) {
				m.runFrameDspHeld();
				if (m.hostAccesses() != m_heldAccesses)
					m_asleep = false;
			}
			if (m_asleep && m_dacQuiet >= kDacFlush) {
				for (auto *j : jack)
					if (j != nullptr)
						j[s] = 0;
				continue;
			}
			if (!m_asleep) {
				m_silentFrames = 0;
				resetInput();
			}
		}
		while (m_outRes[0].needsInput()) {
			if (m_asleep) {
				// the DSP held at silence: the DACs' noise runs on until they mute
				pushDac(nullptr);
				continue;
			}
			if (inL != nullptr) {
				// the next input frame, once a few are waiting (the two rates' steps don't line up)
				if (!m_inPrimed && m_inCount >= 4)
					m_inPrimed = true;
				if (m_inPrimed && m_inCount > 0) {
					m.setInput(m_inFifo[0][size_t(m_inRead)], m_inFifo[1][size_t(m_inRead)]);
					m_inRead = (m_inRead + 1) % kInFifo;
					--m_inCount;
				} else {
					m.setInput(0, 0);
					m_inPrimed = false;
				}
			}
			m.runFrame();
			bool silent = true;
			for (int j = 0; j < virusc::Machine::kOutputs; ++j)
				silent = silent && std::abs(m.out(j)) < kSilence;
			pushDac(&m);
			if (silent) {
				if (++m_silentFrames >= kSleepFrames && m_notesHeld == 0 && !m_tempo.playing()) {
					m_asleep = true;
					m_heldAccesses = m.hostAccesses();
					m_heldDebt = 0;
				}
			} else
				m_silentFrames = 0;
		}
		for (int j = 0; j < virusc::Machine::kOutputs; ++j)
			if (m_pairOn[size_t(j / 2)]) {
				const float y = m_outRes[size_t(j)].pop();
				if (jack[j] != nullptr)
					jack[j][s] = y;
			}
	}

	midi.clear();
	m.takeMidiOut([&](const uint8_t *bytes, size_t count) { midiOutBytes(bytes, count, midi); });
	publishDisplay(m);
}

// MIDI out as the board sends it: whole messages this block, a message still being sent kept for
// the next one. A SysEx goes out whole, up to kMaxSysex bytes, and a real-time byte inside it on
// its own, ahead of it. A longer one is dropped, and so is the rest of it up to its F7.
void VirusCProcessor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)
{
	m_midiOut.add(bytes, count, midi);
}

juce::AudioProcessorEditor *VirusCProcessor::createEditor() { return new VirusCEditor(*this); }

void VirusCProcessor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", kModelVersion, nullptr);
	std::vector<uint8_t> ram, flash;
	const bool live = m_live.load(std::memory_order_acquire); // switched on and booting: the worker answers
	if (m_ready.load(std::memory_order_acquire) || live) {
		m_ramAsk.store(1, std::memory_order_release);
		for (const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(400); m_ramAsk.load(std::memory_order_acquire) != 2 && std::chrono::steady_clock::now() < end;)
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		if (m_ramAsk.load(std::memory_order_acquire) == 2) {
			ram = m_ramCopy;
			flash = m_flashCopy;
		} else if (live && !m_ready.load(std::memory_order_acquire)) { // still rehearsing: what it boots with
			ram = m_bootRam;
			flash = m_bootFlash;
		} else {
			// no audio running: the machine is ours
			const juce::SpinLock::ScopedLockType lock(m_audioLock);
			ram = m_machine->ram();
			flash = m_machine->flashChanges();
		}
		m_ramAsk.store(0, std::memory_order_release);
	} else { // still booting: what it is booting with
		ram = m_bootRam;
		flash = m_bootFlash;
	}
	if (!m_powered) { // switched off: what the battery and the flash hold
		ram = m_offRam;
		flash = m_offFlash;
	}
	if (!ram.empty())
		state.setProperty("ram", juce::var(juce::MemoryBlock(ram.data(), ram.size())), nullptr);
	if (!flash.empty())
		state.setProperty("flash", juce::var(juce::MemoryBlock(flash.data(), flash.size())), nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void VirusCProcessor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = state.getProperty("model", kModelVersion);
	std::vector<uint8_t> ram;
	if (auto *block = state.getProperty("ram").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		ram.assign(p, p + block->getSize());
	}
	std::vector<uint8_t> flash;
	if (auto *block = state.getProperty("flash").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		flash.assign(p, p + block->getSize());
	}
	state.removeProperty("ram", nullptr);
	state.removeProperty("flash", nullptr);
	const bool hasSync = state.getChildWithProperty("id", kSyncId).isValid();
	m_params.replaceState(state);
	if (!hasSync || standaloneApp()) // saved before it had SYNC: as it played then; and the app has no transport to follow
		m_params.getParameter(kSyncId)->setValueNotifyingHost(0.0f);
	for (int i = 0; i < virusc::kKnobs; ++i)
		m_knobSent[size_t(i)] = juce::roundToInt(m_knobParams[size_t(i)]->load());
	m_powered = true;
	startBoot(ram, flash);
}
