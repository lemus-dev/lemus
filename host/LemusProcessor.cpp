#include "LemusProcessor.h"
#include "Artwork.h"
#include "LemusEditor.h"

#include <algorithm>

#if defined(_MSC_VER) && defined(_DLL)
#error "Build with Microsoft's C++ library in the plugin (CMAKE_MSVC_RUNTIME_LIBRARY in CMakeLists.txt): a DAW's older copy crashes it"
#endif

namespace {

// Saved state: a ValueTree with the machine's ID and the machine's own state, as it saves it.
const juce::Identifier kStateType{"LEMUS"};
const juce::Identifier kVersion{"version"};
const juce::Identifier kMachine{"machine"};
const juce::Identifier kMachineState{"state"};
const juce::Identifier kSavedBy{"savedBy"}; // the Lemus release that saved it
const juce::Identifier kHeld{"held"};       // the notes and pedals held as it was saved, if any (addHeld)
constexpr size_t kHeldBytes = 16 * 16 + 2;
constexpr int kStateVersion = 1;

} // namespace

// Runs the machine in real time, in short blocks, while an editor is open and the host isn't
// calling (LemusProcessor::runIdle). The host's calls come first: the callback lock is held for one
// short block at a time, so a host that starts again waits for that at most.
class LemusProcessor::IdleRunner final : public juce::Thread {
public:
	explicit IdleRunner(LemusProcessor &p) : juce::Thread("Lemus panel"), m_proc(p) { startThread(juce::Thread::Priority::high); }
	~IdleRunner() override { stopThread(-1); }

	void run() override
	{
		juce::AudioBuffer<float> buffer;
		juce::MidiBuffer midi;
		double due = 0; // the time the machine has run to, in ms
		while (!threadShouldExit()) {
			const double now = juce::Time::getMillisecondCounterHiRes();
			if (due < now - 100.0)
				due = now; // just started, or the computer is too slow: the time is let go
			while (due < now + 5.0 && !threadShouldExit()) {
				const double ran = m_proc.runIdle(buffer, midi);
				due = ran > 0 ? due + ran : 0;
				if (ran <= 0)
					break;
			}
			wait(due == 0 ? 50 : 5);
		}
		m_proc.m_idling.store(false, std::memory_order_relaxed);
	}

private:
	LemusProcessor &m_proc;
};

constexpr double kFar = 1e7; // quarter notes: weeks at any tempo

// A machine that follows the transport counts clocks from these: a place or a tempo that isn't a
// number, or is out of all reason, had its loops never end. A bad one is left out, as a host that doesn't
// tell it (tests/plugin.cpp, testBadNumbers).
juce::Optional<juce::AudioPlayHead::PositionInfo> LemusProcessor::PlayHead::checked(juce::Optional<PositionInfo> p)
{
	if (!p.hasValue())
		return p;
	const auto within = [](juce::Optional<double> v, double lo, double hi) { return v.hasValue() && *v >= lo && *v <= hi; }; // (NaN isn't)
	if (!within(p->getPpqPosition(), -kFar, kFar))
		p->setPpqPosition({});
	if (!within(p->getPpqPositionOfLastBarStart(), -kFar, kFar))
		p->setPpqPositionOfLastBarStart({});
	if (!within(p->getBpm(), 1.0, 2000.0))
		p->setBpm({});
	if (const auto loop = p->getLoopPoints(); loop.hasValue() && !(within(loop->ppqStart, -kFar, kFar) && within(loop->ppqEnd, -kFar, kFar))) {
		p->setLoopPoints({});
		p->setIsLooping(false);
	}
	return p;
}

// Where the host is, once for each of its blocks, whether or not the machine asks. One that plays without telling
// its place in quarter notes gets one: its sample position's at Play and where that jumps, else (and from 0 without
// one) counted on from the block before, and with it the tempo it is counted at.
void LemusProcessor::PlayHead::nextBlock(int samples, double rate)
{
	m_now = host != nullptr ? checked(host->getPosition()) : juce::Optional<PositionInfo>();
	if (!m_now.hasValue() || !m_now->getIsPlaying()) {
		m_counting = false;
		return;
	}
	const double bpm = m_now->getBpm().orFallback(120.0), perSample = bpm / 60.0 / rate;
	juce::Optional<double> at;
	if (const auto s = m_now->getTimeInSamples(); s.hasValue() && std::abs(double(*s) * perSample) <= kFar)
		at = double(*s);
	if (!m_now->getPpqPosition().hasValue()) {
		double place = m_counting ? m_next : 0.0;
		const bool jumped = !m_wrapped && m_at.hasValue() && at.hasValue() && *at != *m_at && std::abs(*at - *m_at - m_length) > 0.001 * rate; // (the same again tells nothing)
		if (at.hasValue() && (!m_counting || jumped))
			place = *at * perSample;
		m_now->setPpqPosition(place);
		m_now->setBpm(bpm);
	}
	const double place = *m_now->getPpqPosition();
	m_next = place + samples * perSample;
	const auto loop = m_now->getLoopPoints();
	m_wrapped = m_now->getIsLooping() && loop.hasValue() && loop->ppqEnd > loop->ppqStart && place < loop->ppqEnd && m_next >= loop->ppqEnd;
	if (m_wrapped)
		m_next = loop->ppqStart + std::fmod(m_next - loop->ppqEnd, loop->ppqEnd - loop->ppqStart);
	// (a block it splits up may tell the same position for each part)
	m_length = m_counting && at.hasValue() && m_at.hasValue() && *at == *m_at ? m_length + samples : samples;
	m_at = at;
	m_counting = true;
}

juce::Optional<juce::AudioPlayHead::PositionInfo> LemusProcessor::PlayHead::getPosition() const
{
	if (host != nullptr)
		return m_last = m_now;
	auto stopped = m_last;
	if (stopped.hasValue()) {
		stopped->setIsPlaying(false);
		stopped->setIsRecording(false);
	}
	return stopped;
}

void LemusProcessor::PlayHead::transportPlay(bool shouldStartPlaying)
{
	if (host != nullptr)
		host->transportPlay(shouldStartPlaying);
}

void LemusProcessor::PlayHead::transportRecord(bool shouldStartRecording)
{
	if (host != nullptr)
		host->transportRecord(shouldStartRecording);
}

void LemusProcessor::PlayHead::transportRewind()
{
	if (host != nullptr)
		host->transportRewind();
}

juce::AudioProcessor::BusesProperties LemusProcessor::buses()
{
	const auto stereo = juce::AudioChannelSet::stereo();
	auto b = kInstrument ? BusesProperties().withOutput("Output", stereo, true)
	                     : BusesProperties().withInput("Input", stereo, true).withOutput("Output", stereo, true);
#ifdef LEMUS_MACHINE
	// a machine's own plugin: its other outputs too, and its side-chain input (MachineInfo::outputs,
	// sideChain)
	if (const auto *info = lemus::findMachine(LEMUS_MACHINE)) {
		for (const auto &name : info->outputs)
			b = b.withOutput(name, info->stereoOutputs ? stereo : juce::AudioChannelSet::mono(), false);
		if (info->sideChain.isNotEmpty())
			b = b.withInput(info->sideChain, stereo, false);
	}
#endif
	return b;
}

juce::VST3ClientExtensions *LemusProcessor::getVST3ClientExtensions()
{
	// An instrument's input is a side-chain: VST3 hosts offer one to route only on an aux bus.
	struct SideChain final : juce::VST3ClientExtensions {
		bool getPluginHasMainInput() const override { return false; }
	};
	static SideChain sideChain;
	return kInstrument && getBusCount(true) > 0 ? &sideChain : nullptr;
}

LemusProcessor::LemusProcessor() : AudioProcessor(buses())
{
	for (int i = 0; i < kSlots; ++i) {
		auto *p = new lemus::SlotParameter(i);
		m_slots[size_t(i)] = p;
		addParameter(p);
	}
#ifdef LEMUS_MACHINE
	// A machine's own plugin: the machine is there from the start. Without its required ROMs the
	// instance waits for them, as for a session's machine that couldn't be loaded.
	if (const auto *info = lemus::findMachine(LEMUS_MACHINE)) {
		if (auto machine = createMachine(*info))
			install(*info, std::move(machine), false);
		else
			m_missingId = info->id;
	}
#endif
}

LemusProcessor::~LemusProcessor()
{
	m_idleRunner.reset();
	if (m_machine != nullptr)
		m_machine->removeListener(this);
}

bool LemusProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
		return false;
	for (int b = 1; b < layouts.outputBuses.size(); ++b) {
		const auto &set = layouts.outputBuses.getReference(b);
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono() && set != juce::AudioChannelSet::stereo())
			return false;
	}
	if (kInstrument) {
		// a side-chain (MachineInfo::sideChain): off, mono or stereo
		for (const auto &set : layouts.inputBuses)
			if (!set.isDisabled() && set != juce::AudioChannelSet::mono() && set != juce::AudioChannelSet::stereo())
				return false;
		return true;
	}
	// an effect's side-chain (MachineInfo::sideChain): off, mono or stereo
	for (int b = 1; b < layouts.inputBuses.size(); ++b) {
		const auto &set = layouts.inputBuses.getReference(b);
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono() && set != juce::AudioChannelSet::stereo())
			return false;
	}
	const auto in = layouts.getMainInputChannelSet();
#ifdef LEMUS_MACHINE
	// a machine's own plugin: mono in, stereo out too where the machine takes it
	// (MachineInfo::monoToStereo)
	if (const auto *info = lemus::findMachine(LEMUS_MACHINE); info != nullptr && info->monoToStereo)
		if (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo())
			return true;
#endif
	return in == out;
}

bool LemusProcessor::configure(juce::AudioProcessor &machine)
{
	machine.setNonRealtime(isNonRealtime());
	auto layout = getBusesLayout();
	bool monoOuts = false;
	if (!machine.setBusesLayout(layout)) {
		// a machine whose other outs are mono jacks, in a host that opens them in stereo: each goes to
		// both sides (runMachine)
		for (int b = 1; b < layout.outputBuses.size(); ++b)
			if (auto &set = layout.outputBuses.getReference(b); set == juce::AudioChannelSet::stereo())
				set = juce::AudioChannelSet::mono();
		monoOuts = machine.setBusesLayout(layout);
		if (!monoOuts)
			machine.setPlayConfigDetails(getTotalNumInputChannels(), getTotalNumOutputChannels(), m_rate, m_block);
	}
	machine.setRateAndBufferSizeDetails(m_rate, m_block);
	machine.prepareToPlay(m_rate, m_block);
	return monoOuts;
}

// The machine on the host's buffer, which holds anything at all where nobody writes (JUCE doesn't clear
// it): what the machine has no output for is silent.
void LemusProcessor::runMachine(juce::AudioProcessor &machine, juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	const int n = buffer.getNumSamples(), outs = juce::jmin(getTotalNumOutputChannels(), buffer.getNumChannels());
	if (!m_monoOuts) {
		machine.processBlock(buffer, midi);
		for (int c = machine.getTotalNumOutputChannels(); c < outs; ++c)
			buffer.clear(c, 0, n);
		return;
	}
	// the main output's channels, then the left one of each other bus
	std::array<float *, 64> channels;
	int count = 0;
	for (int b = 0; b < getBusCount(false); ++b) {
		const int width = getBus(false, b)->getNumberOfChannels(), at = getChannelIndexInProcessBlockBuffer(false, b, 0);
		for (int c = 0; c < (b == 0 ? width : juce::jmin(width, 1)); ++c)
			if (count < int(channels.size()) && at + c < outs)
				channels[size_t(count++)] = buffer.getWritePointer(at + c);
	}
	juce::AudioBuffer<float> mono(channels.data(), count, n);
	machine.processBlock(mono, midi);
	for (int b = 1; b < getBusCount(false); ++b)
		if (const int at = getChannelIndexInProcessBlockBuffer(false, b, 0); getBus(false, b)->getNumberOfChannels() == 2 && at + 1 < outs)
			buffer.copyFrom(at + 1, 0, buffer, at, 0, n);
}

void LemusProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	const juce::ScopedLock sl(getCallbackLock()); // against the machine running without the host (runIdle)
	m_hostCall.store(juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
	m_rate = sampleRate;
	m_playHead.restart();
	m_block = samplesPerBlock;
	m_prepared = true;
	m_inputs.setSize(juce::jmax(0, getTotalNumInputChannels() - getTotalNumOutputChannels()), juce::jmax(1, samplesPerBlock));
	m_releaseMidi.ensureSize(1 << 16);
	if (m_machine != nullptr) {
		m_monoOuts = configure(*m_machine);
		m_configured = true;
	}
}

void LemusProcessor::releaseResources()
{
	const juce::ScopedLock sl(getCallbackLock());
	m_prepared = false;
	if (m_machine != nullptr)
		m_machine->releaseResources();
}

void LemusProcessor::setNonRealtime(bool isNonRealtime) noexcept
{
	AudioProcessor::setNonRealtime(isNonRealtime);
	const juce::ScopedLock sl(getCallbackLock());
	if (m_machine != nullptr)
		m_machine->setNonRealtime(isNonRealtime);
}

void LemusProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	// The wrapper holds the callback lock around this call; machines are swapped under it. (Taken
	// here too, for a caller that doesn't.)
	const juce::ScopedLock sl(getCallbackLock());
	m_hostCall.store(juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
	m_playHead.host = getPlayHead();
	m_playHead.nextBlock(buffer.getNumSamples(), m_rate);
	if (auto *m = m_machine.get()) {
		m->setPlayHead(m_playHead.host != nullptr ? &m_playHead : nullptr);
		if (kInstrument) {
			releaseHeld(midi);
			trackMidi(midi);
		}
		juce::AudioBuffer<float> view;
		auto &b = copyInputs(buffer, view);
		checkInput(b, juce::jmin(getTotalNumInputChannels(), b.getNumChannels()));
		runMachine(*m, b, midi);
		return;
	}
	// Empty instance: an effect passes its main input through (a mono input to both sides), an
	// instrument is silent; the other outputs are zeroed.
	const int from = kInstrument ? 0 : getMainBusNumInputChannels(), outs = getMainBusNumOutputChannels();
	for (int ch = from; ch < juce::jmin(getTotalNumOutputChannels(), buffer.getNumChannels()); ++ch) {
		if (from == 1 && ch < outs)
			buffer.copyFrom(ch, 0, buffer, 0, 0, buffer.getNumSamples());
		else
			buffer.clear(ch, 0, buffer.getNumSamples());
	}
}

// The machine's buffer: the host's, but its channels that are only inputs (an effect's side-chain) a copy. In an
// AU those are the host's own memory, which may be read-only, and checkInput and the machines write to every
// channel they get.
juce::AudioBuffer<float> &LemusProcessor::copyInputs(juce::AudioBuffer<float> &buffer, juce::AudioBuffer<float> &view)
{
	const int outs = getTotalNumOutputChannels(), all = buffer.getNumChannels(), n = buffer.getNumSamples();
	std::array<float *, 64> channels;
	if (all <= outs || all > int(channels.size()) || all - outs > m_inputs.getNumChannels() || n > m_inputs.getNumSamples())
		return buffer;
	for (int c = 0; c < all; ++c) {
		if (c >= outs)
			m_inputs.copyFrom(c - outs, 0, buffer, c, 0, n);
		channels[size_t(c)] = c < outs ? buffer.getWritePointer(c) : m_inputs.getWritePointer(c - outs);
	}
	view.setDataToReferTo(channels.data(), all, n);
	return view;
}

// What comes in goes into filters and delays that remember it: a sample that isn't a number, or is out of
// all reason, silenced an effect or left it howling until it was loaded again (tests/plugin.cpp, testBadNumbers).
void LemusProcessor::checkInput(juce::AudioBuffer<float> &buffer, int channels)
{
	constexpr float kMost = 64.0f; // 36 dB over full scale
	const juce::ScopedNoDenormals noDenormals; // the level squares: a tail's last, tiny samples took their time here
	const int n = buffer.getNumSamples();
	for (int c = 0; c < channels; ++c) {
		if (buffer.getMagnitude(c, 0, n) <= kMost && std::isfinite(buffer.getRMSLevel(c, 0, n)))
			continue;
		auto *d = buffer.getWritePointer(c);
		for (int i = 0; i < n; ++i)
			d[i] = std::isfinite(d[i]) ? juce::jlimit(-kMost, kMost, d[i]) : 0.0f;
	}
}

void LemusProcessor::processBlockBypassed(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	const juce::ScopedLock sl(getCallbackLock());
	m_hostCall.store(juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
	m_playHead.host = getPlayHead();
	m_playHead.nextBlock(buffer.getNumSamples(), m_rate);
	m_letGo = true;
	AudioProcessor::processBlockBypassed(buffer, midi);
}

void LemusProcessor::editorOpened()
{
	JUCE_ASSERT_MESSAGE_THREAD
	if (m_editors++ == 0)
		m_idleRunner = std::make_unique<IdleRunner>(*this);
}

void LemusProcessor::editorClosed()
{
	JUCE_ASSERT_MESSAGE_THREAD
	if (--m_editors == 0)
		m_idleRunner.reset();
}

double LemusProcessor::runIdle(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	// Tried, not waited for: the host has it while it calls, and the message thread may hold it.
	const juce::ScopedTryLock sl(getCallbackLock());
	if (!sl.isLocked())
		return 0;
	auto *m = m_machine.get();
	// A host that renders offline, or fills a long buffer ahead while it plays, calls in bursts: the
	// machine's time is the host's then. So never offline, and sooner after a block that was stopped.
	const uint32_t since = juce::Time::getMillisecondCounter() - m_hostCall.load(std::memory_order_relaxed);
	const bool run = m != nullptr && m_configured && !isNonRealtime() && !isSuspended() && !m->isSuspended() && m_rate > 0 &&
	                 since > (m_playHead.wasStopped() ? 300u : 1000u);
	m_idling.store(run, std::memory_order_relaxed);
	if (!run)
		return 0;
	buffer.setSize(juce::jmax(1, getTotalNumInputChannels(), getTotalNumOutputChannels()), juce::jlimit(1, 128, m_block), false, false, true);
	buffer.clear();
	midi.clear();
	m_playHead.host = nullptr;
	m_playHead.restart();
	m->setPlayHead(m_playHead.hasPosition() ? &m_playHead : nullptr);
	if (kInstrument)
		releaseHeld(midi);
	runMachine(*m, buffer, midi);
	return 1000.0 * buffer.getNumSamples() / m_rate;
}

void LemusProcessor::trackMidi(const juce::MidiBuffer &midi)
{
	for (const auto meta : midi) {
		if (meta.numBytes < 3)
			continue;
		const int status = meta.data[0] & 0xf0, ch = meta.data[0] & 0x0f, d1 = meta.data[1] & 127, d2 = meta.data[2] & 127;
		if (status == 0x90 && d2 > 0)
			m_heldNotes[size_t(ch)].set(size_t(d1));
		else if (status == 0x80 || status == 0x90)
			m_heldNotes[size_t(ch)].reset(size_t(d1));
		else if (status == 0xb0 && d1 == 64)
			m_sustained = uint16_t(d2 >= 64 ? m_sustained | (1u << ch) : m_sustained & ~(1u << ch));
		else if (status == 0xb0 && (d1 == 120 || d1 == 123)) // all sound off, all notes off
			m_heldNotes[size_t(ch)].reset();
	}
}

void LemusProcessor::releaseHeld(juce::MidiBuffer &midi)
{
	const bool live = std::exchange(m_letGo, false), saved = std::exchange(m_letGoSaved, false);
	if (!live && !saved)
		return;
	auto notes = m_savedNotes;
	uint16_t pedals = m_savedPedals;
	m_savedNotes = {};
	m_savedPedals = 0;
	if (live) {
		for (size_t ch = 0; ch < 16; ++ch)
			notes[ch] |= m_heldNotes[ch];
		pedals = uint16_t(pedals | m_sustained);
		m_heldNotes = {}; // (let go of here, as the idle runner doesn't track)
		m_sustained = 0;
	}
	// the releases, then the block's own MIDI after them (a note played again at sample 0 sounds), in the room the
	// buffers already have
	m_releaseMidi.data.clearQuick();
	m_releaseMidi.data.addArray(midi.data);
	midi.data.clearQuick();
	for (int ch = 0; ch < 16; ++ch) {
		for (int note = 0; note < 128; ++note)
			if (notes[size_t(ch)][size_t(note)])
				midi.addEvent(juce::MidiMessage::noteOff(ch + 1, note), 0);
		if (pedals >> ch & 1)
			midi.addEvent(juce::MidiMessage::controllerEvent(ch + 1, 64, 0), 0);
	}
	midi.data.addArray(m_releaseMidi.data);
	m_releaseMidi.data.clearQuick();
}

// A session's held notes and pedals: a bit for each note of each channel, then a bit for each channel's pedal.
void LemusProcessor::addHeld(juce::MemoryBlock &to)
{
	if (!kInstrument)
		return;
	const juce::ScopedLock sl(getCallbackLock()); // (the audio thread writes them)
	auto *bytes = static_cast<uint8_t *>(to.getData());
	for (size_t ch = 0; ch < 16; ++ch)
		for (size_t note = 0; note < 128; ++note)
			if (m_heldNotes[ch][note] || m_savedNotes[ch][note])
				bytes[ch * 16 + note / 8] |= uint8_t(1u << (note % 8));
	const uint16_t pedals = m_sustained | m_savedPedals;
	bytes[256] |= uint8_t(pedals & 0xff);
	bytes[257] |= uint8_t(pedals >> 8);
}

void LemusProcessor::letGoOfSaved(const juce::var &saved)
{
	if (!kInstrument)
		return;
	const auto *block = saved.getBinaryData();
	const auto *bytes = block != nullptr && block->getSize() == kHeldBytes ? static_cast<const uint8_t *>(block->getData()) : nullptr;
	const juce::ScopedLock sl(getCallbackLock());
	m_savedNotes = {};
	m_savedPedals = 0;
	if (bytes != nullptr) {
		for (size_t ch = 0; ch < 16; ++ch)
			for (size_t note = 0; note < 128; ++note)
				if ((bytes[ch * 16 + note / 8] >> (note % 8) & 1) && !m_heldNotes[ch][note])
					m_savedNotes[ch].set(note);
		m_savedPedals = uint16_t((bytes[256] | bytes[257] << 8) & ~m_sustained);
	}
	m_letGoSaved = m_savedPedals != 0 || std::any_of(m_savedNotes.begin(), m_savedNotes.end(), [](const auto &b) { return b.any(); });
}

std::vector<lemus::RomSpec> LemusProcessor::missingRoms(const lemus::MachineInfo &info, bool extras)
{
	std::vector<lemus::RomSpec> missing;
	lemus::romfolder::load(lemus::romfolder::location(info.id), info.roms, &missing);
	if (!extras)
		missing.erase(std::remove_if(missing.begin(), missing.end(), [](const lemus::RomSpec &r) { return r.extra; }), missing.end());
	return missing;
}

bool LemusProcessor::anyRequired(const std::vector<lemus::RomSpec> &roms)
{
	return std::any_of(roms.begin(), roms.end(), [](const lemus::RomSpec &r) { return !r.optional; });
}

std::unique_ptr<juce::AudioProcessor> LemusProcessor::createMachine(const lemus::MachineInfo &info)
{
	const auto folder = lemus::romfolder::location(info.id);
	std::vector<lemus::RomSpec> missing;
	auto roms = lemus::romfolder::load(folder, info.roms, &missing);
	if (missing.size() < info.roms.size())
		lemus::romfolder::keepLocation(info.id, folder);
	if (anyRequired(missing))
		return nullptr;
	// With every ROM, the answer to the prompt is forgotten: if one goes missing later, it shows again.
	if (!info.roms.empty() && missing.empty() && lemus::romPromptAnswered(info.id))
		lemus::setRomPromptAnswered(info.id, false);
	// The artwork: any pack is used, and a machine with places takes their own files too. Without
	// places and without a pack, the machine's blank pack goes in the folder for the user to fill in;
	// with places, a blank one an earlier release wrote comes out.
	const auto &spec = info.artwork;
	const auto art = lemus::romfolder::findAllArtwork(folder, spec);
	if (!art.empty())
		lemus::romfolder::keepLocation(info.id, folder);
	lemus::romfolder::addArtwork(roms, spec, art);
	if (!spec.places.empty())
		lemus::romfolder::removeBlankArtwork(folder, spec);
	else if (art.pack.data.isEmpty())
		lemus::romfolder::installBlankArtwork(folder, spec);
	auto machine = info.create(roms);
	// a missing extra isn't a reduced mode (RomSpec::extra)
	missing.erase(std::remove_if(missing.begin(), missing.end(), [](const lemus::RomSpec &r) { return r.extra; }), missing.end());
	juce::StringArray without;
	for (const auto &r : missing)
		without.add("Without " + r.name + ": " + r.without + ".");
	m_romNote = without.joinIntoString("\n");
	m_without = missing;
	m_artworkNote = artworkNote(spec, art);
	m_artworkPrint = fingerprint(art);
	return machine;
}

juce::String LemusProcessor::artworkNote(const lemus::ArtworkSpec &spec, const lemus::romfolder::ArtworkFound &art)
{
	if (spec.name.isEmpty())
		return {};
	if (spec.places.empty())
		return art.pack.data.isEmpty() ? "No artwork pack: the panel's brand marks come from " + spec.name + " in your ROM folder."
		                               : "Artwork: " + art.pack.where + ".";
	if (art.empty())
		return "No artwork: the panel's brand marks come from your own files, " +
		       (spec.plugin.isNotEmpty() ? "named like " + spec.plugin + "-" + spec.places.front().id + ".svg," : "in artwork/" + spec.folder() + "/") + " in your ROM folder (ROMs on the bar lists them).";
	if (art.places.empty())
		return "Artwork: " + art.pack.where + ".";
	juce::StringArray from; // the folders, the zip
	for (const auto &p : art.places) {
		const int slash = p.where.lastIndexOfAnyOf("/\\");
		from.addIfNotAlreadyThere(p.file == juce::File() ? p.where.upToFirstOccurrenceOf(".zip", true, true)
		                          : slash >= 0           ? p.where.substring(0, slash + 1)
		                                                 : juce::String("your ROM folder"));
	}
	juce::String note = "Artwork: " + juce::String(int(art.places.size())) + " of " + juce::String(int(spec.places.size())) + " places from " +
	                    from.joinIntoString(" and ");
	return note + (art.pack.data.isEmpty() || art.places.size() == spec.places.size() ? "." : ", the others from " + art.pack.where + ".");
}

// What artwork the folder had: each file's path and checksum.
juce::String LemusProcessor::fingerprint(const lemus::romfolder::ArtworkFound &art)
{
	juce::StringArray print{art.pack.where + " " + lemus::sha1Hex(art.pack.data.getData(), art.pack.data.getSize())};
	for (const auto &p : art.places)
		print.add(p.where + " " + lemus::sha1Hex(p.data.getData(), p.data.getSize()));
	return print.joinIntoString("\n");
}

bool LemusProcessor::reloadArtwork()
{
	JUCE_ASSERT_MESSAGE_THREAD
	if (m_info == nullptr || m_machine == nullptr)
		return false;
	const auto &spec = m_info->artwork;
	const auto folder = lemus::romfolder::location(m_info->id);
	const auto art = lemus::romfolder::findAllArtwork(folder, spec);
	if (!art.empty())
		lemus::romfolder::keepLocation(m_info->id, folder);
	const auto print = fingerprint(art);
	if (print == m_artworkPrint)
		return false;
	m_artworkPrint = print;
	if (auto *user = dynamic_cast<lemus::ArtworkUser *>(m_machine.get())) {
		lemus::RomSet roms;
		lemus::romfolder::addArtwork(roms, spec, art);
		user->setArtwork(lemus::Artwork::load(roms, spec));
	}
	m_artworkNote = artworkNote(spec, art);
	++m_artworkVersion;
	sendChangeMessage();
	return true;
}

bool LemusProcessor::selectMachine(const juce::String &id)
{
	JUCE_ASSERT_MESSAGE_THREAD
	const auto *info = lemus::findMachine(id);
	if (info == nullptr)
		return false;
	if (m_info == info)
		return true;
	auto machine = createMachine(*info);
	if (machine == nullptr)
		return false;
	install(*info, std::move(machine), true);
	return true;
}

bool LemusProcessor::retryMissing()
{
	const auto *info = m_missingId.isNotEmpty() ? lemus::findMachine(m_missingId) : nullptr;
	auto machine = info != nullptr ? createMachine(*info) : nullptr;
	if (machine == nullptr)
		return false;
	machine->setStateInformation(m_missingState.getData(), int(m_missingState.getSize()));
	install(*info, std::move(machine), true);
	return true;
}

bool LemusProcessor::reloadWithRoms()
{
	JUCE_ASSERT_MESSAGE_THREAD
	if (m_info == nullptr || m_without.empty())
		return false;
	if (missingRoms(*m_info).size() >= m_without.size())
		return false;
	juce::MemoryBlock state;
	m_machine->getStateInformation(state);
	auto machine = createMachine(*m_info);
	if (machine == nullptr)
		return false;
	machine->setStateInformation(state.getData(), int(state.getSize()));
	install(*m_info, std::move(machine), true);
	return true;
}

bool LemusProcessor::resetMachine()
{
	JUCE_ASSERT_MESSAGE_THREAD
	if (m_info == nullptr)
		return false;
	auto machine = createMachine(*m_info);
	if (machine == nullptr)
		return false;
	install(*m_info, std::move(machine), true);
	return true;
}

void LemusProcessor::install(const lemus::MachineInfo &info, std::unique_ptr<juce::AudioProcessor> machine, bool announceValues)
{
	jassert(machine != nullptr);
	const auto &params = machine->getParameters();
	jassert(params.size() <= kSlots); // the machine has more parameters than the host has slots

	machine->addListener(this);
	const bool monoOuts = m_prepared && configure(*machine); // the one playing keeps its own until the swap

	std::unique_ptr<juce::AudioProcessor> old;
	{
		const juce::ScopedLock sl(getCallbackLock());
		for (int i = 0; i < kSlots; ++i)
			m_slots[size_t(i)]->setTarget(i < params.size() ? params[i] : nullptr);
		old = std::exchange(m_machine, std::move(machine));
		m_monoOuts = monoOuts;
		m_configured = m_prepared;
		m_info = &info;
		m_heldNotes = {}; // the new machine holds no notes
		m_sustained = 0;
		m_letGo = false;
		m_savedNotes = {};
		m_savedPedals = 0;
		m_letGoSaved = false;
		m_missingId.clear();
		m_missingState.reset();
	}
	if (old != nullptr) {
		old->removeListener(this);
		old->releaseResources();
		m_retired.push_back(std::move(old));
	}

	m_tail.store(m_machine->getTailLengthSeconds());
	setLatencySamples(m_machine->getLatencySamples());
	updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withParameterInfoChanged(true).withNonParameterStateChanged(true));
	// Picked in the editor: tell the host each slot's new value. (A session load doesn't need
	// this; the wrapper reads every value back after setStateInformation.)
	if (announceValues)
		for (auto *s : m_slots)
			if (s->target() != nullptr) {
				s->beginChangeGesture();
				s->sendValueChangedMessageToListeners(s->getValue());
				s->endChangeGesture();
			}
	sendChangeMessage();
}

void LemusProcessor::audioProcessorParameterChanged(juce::AudioProcessor *, int index, float newValue)
{
	// A change the machine made itself (its editor, MIDI, a preset): tell the host. Host changes
	// pass through here too, on their way in from a slot; those don't go back out.
	if (lemus::SlotParameter::forwardingFromHost() || index < 0 || index >= kSlots)
		return;
	m_slots[size_t(index)]->sendValueChangedMessageToListeners(newValue);
}

void LemusProcessor::audioProcessorParameterChangeGestureBegin(juce::AudioProcessor *, int index)
{
	if (index >= 0 && index < kSlots)
		m_slots[size_t(index)]->beginChangeGesture();
}

void LemusProcessor::audioProcessorParameterChangeGestureEnd(juce::AudioProcessor *, int index)
{
	if (index >= 0 && index < kSlots)
		m_slots[size_t(index)]->endChangeGesture();
}

void LemusProcessor::audioProcessorChanged(juce::AudioProcessor *p, const juce::AudioProcessorListener::ChangeDetails &details)
{
	if (p != m_machine.get())
		return; // a machine being set up, or one already replaced
	if (details.latencyChanged)
		setLatencySamples(p->getLatencySamples());
	updateHostDisplay(juce::AudioProcessorListener::ChangeDetails()
	                      .withParameterInfoChanged(details.parameterInfoChanged)
	                      .withProgramChanged(details.programChanged)
	                      .withNonParameterStateChanged(details.nonParameterStateChanged));
}

juce::AudioProcessorEditor *LemusProcessor::createEditor()
{
	return new LemusEditor(*this);
}

void LemusProcessor::getStateInformation(juce::MemoryBlock &destData)
{
	juce::ValueTree state(kStateType);
	state.setProperty(kVersion, kStateVersion, nullptr);
	state.setProperty(kSavedBy, JucePlugin_VersionString, nullptr);
	if (m_machine != nullptr) {
		// what the DAW holds, before and after the machine's state is taken: a note either side of it is let go of
		juce::MemoryBlock held(kHeldBytes, true);
		addHeld(held);
		juce::MemoryBlock machineState;
		m_machine->getStateInformation(machineState);
		addHeld(held);
		state.setProperty(kMachine, m_info->id, nullptr);
		state.setProperty(kMachineState, machineState, nullptr);
		if (std::any_of(static_cast<const char *>(held.getData()), static_cast<const char *>(held.getData()) + held.getSize(), [](char b) { return b != 0; }))
			state.setProperty(kHeld, held, nullptr);
	} else if (m_missingId.isNotEmpty()) {
		state.setProperty(kMachine, m_missingId, nullptr);
		state.setProperty(kMachineState, m_missingState, nullptr);
	}
	juce::MemoryOutputStream out(destData, false);
	state.writeToStream(out);
}

void LemusProcessor::setStateInformation(const void *data, int sizeInBytes)
{
	const auto state = juce::ValueTree::readFromData(data, size_t(sizeInBytes));
	if (!state.hasType(kStateType))
		return;
	const juce::String id = state[kMachine];
	juce::MemoryBlock machineState;
	if (const auto *block = state[kMachineState].getBinaryData())
		machineState = *block;
	if (id.isEmpty())
		return; // saved before a machine was picked

	if (m_info != nullptr && m_info->id == id) {
		m_machine->setStateInformation(machineState.getData(), int(machineState.getSize()));
		letGoOfSaved(state[kHeld]);
		return;
	}
	if (const auto *info = lemus::findMachine(id))
		if (auto machine = createMachine(*info)) {
			machine->setStateInformation(machineState.getData(), int(machineState.getSize()));
			install(*info, std::move(machine), false);
			letGoOfSaved(state[kHeld]);
			return;
		}
	// Not in this build, or its ROMs are missing.
	if (m_machine == nullptr) {
		m_missingId = id;
		m_missingState = machineState;
		sendChangeMessage();
	}
}

juce::String LemusProcessor::saveStateTo(const juce::File &file)
{
	JUCE_ASSERT_MESSAGE_THREAD
	juce::MemoryBlock data;
	getStateInformation(data);
	if (!file.replaceWithData(data.getData(), data.getSize()))
		return "Couldn't write " + file.getFullPathName() + ".";
	return {};
}

juce::String LemusProcessor::loadStateFrom(const juce::File &file)
{
	JUCE_ASSERT_MESSAGE_THREAD
	const juce::String notOurs = file.getFileName() + " isn't a saved " + JucePlugin_Name + " state.";
	if (file.getSize() > 256 * 1024 * 1024)
		return notOurs;
	juce::MemoryBlock data;
	if (!file.loadFileAsData(data))
		return "Couldn't read " + file.getFullPathName() + ".";
	// The tree's type comes first, as a terminated string: anything else isn't ours.
	const auto type = kStateType.toString();
	if (data.getSize() <= size_t(type.length()) || std::memcmp(data.getData(), type.toRawUTF8(), size_t(type.length()) + 1) != 0)
		return notOurs;
	const auto state = juce::ValueTree::readFromData(data.getData(), data.getSize());
	const juce::String id = state[kMachine];
	if (!state.hasType(kStateType) || id.isEmpty())
		return notOurs;
	const auto *info = lemus::findMachine(id);
	if (info == nullptr)
		return file.getFileName() + " is a state of another machine (" + id + "), which " + JucePlugin_Name + " doesn't have.";
	juce::MemoryBlock machineState;
	if (const auto *block = state[kMachineState].getBinaryData())
		machineState = *block;

	if (m_info == info) {
		const bool wasSuspended = isSuspended();
		suspendProcessing(true);
		m_machine->setStateInformation(machineState.getData(), int(machineState.getSize()));
		letGoOfSaved(state[kHeld]);
		suspendProcessing(wasSuspended);
		updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
		return {};
	}
	auto machine = createMachine(*info);
	if (machine == nullptr)
		return file.getFileName() + " is a state of the " + info->name + ", whose ROMs aren't in your ROM folder.";
	machine->setStateInformation(machineState.getData(), int(machineState.getSize()));
	install(*info, std::move(machine), true);
	letGoOfSaved(state[kHeld]);
	return {};
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter()
{
	return new LemusProcessor();
}
