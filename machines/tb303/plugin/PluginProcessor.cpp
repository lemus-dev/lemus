#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PowerSwitch.h"


#include <algorithm>
#include <cmath>
#include <utility>

namespace {
juce::String knobText(float v) { return juce::String(v * 10.0f, 2); }


// FULL CUT OFF (SERVICE, PARTS: VR3's law): how high the cutoff reaches at full CUT OFF (the ring at
// full RESONANCE, no env mod), 1.2 to 3 kHz, as a unit whose CUT OFF pot has the share of its
// track at mid rotation that gets there (TM3 still holds cutoff centre). Real units spread upwards
// from Din Sync's ~1.4 kHz (the measured unit's own law); the pot's printed
// law (15 % at mid) gives ~2.4 kHz, Whittle's typical unit ~2.5. It ships at 2.3 kHz (decided
// 2026-12-07): about where the recorded units' own pots land once calibrated to the service notes'
// 2.0 ms (2.0-2.7 kHz), and where model 1 shipped. The measured unit's own law gives kUnitTopHz at the
// factory's TM3; the measured units themselves, trimmed slower, reach 1.4-1.5 kHz.
constexpr float kTopLowHz = 1200, kTopHighHz = 3000, kTopDefaultHz = 2300, kUnitTopHz = 1848;

// The pot law against the top it gives, at each model's unit: (log Hz, log share at mid), Hz
// rising. Worked out once, on the message thread (the parameter layout asks first).
const std::vector<std::pair<double, double>> &topLaw(int model)
{
	static const auto laws = [] {
		std::array<std::vector<std::pair<double, double>>, TB303Processor::kModelVersion> all;
		for (int m = 1; m <= TB303Processor::kModelVersion; ++m) {
			auto c = tb303::unitCalibration(m);
			if (m >= 2) // at the factory's TM3 (model 1: the unit's own ring)
				c.vcfRingHz = tb303::trims::tm3RingHz(TB303Processor::trimDefaults(m).tm3);
			std::vector<double> mids{c.taperAMid}; // the unit's own law exactly, and a grid around it
			for (double x = 0.6; x > 0.003; x *= 0.94)
				if (std::abs(x / c.taperAMid - 1) > 0.01)
					mids.push_back(x);
			std::sort(mids.begin(), mids.end(), std::greater<>());
			auto &pts = all[size_t(m - 1)];
			for (double x : mids) {
				c.cutoffTaperMid = x;
				pts.push_back({std::log(tb303::fullCutOffHz(c)), std::log(x)});
			}
		}
		return all;
	}();
	return laws[size_t(std::clamp(model, 1, TB303Processor::kModelVersion) - 1)];
}

double potMidForTop(double hz, int model)
{
	const auto &law = topLaw(model);
	const double x = std::log(hz);
	if (x <= law.front().first)
		return std::exp(law.front().second);
	for (size_t i = 1; i < law.size(); ++i)
		if (x <= law[i].first) {
			const double t = (x - law[i - 1].first) / (law[i].first - law[i - 1].first);
			return std::exp(law[i - 1].second + t * (law[i].second - law[i - 1].second));
		}
	return std::exp(law.back().second);
}
} // namespace

// The rotation whose readout shows the number typed (a readout rises or falls all the way across).
static float rotationFor(const std::function<juce::String(double)> &text, const juce::String &typed)
{
	const auto number = [](const juce::String &t) { return t.retainCharacters("-+.0123456789").getDoubleValue(); };
	const double want = number(typed);
	const bool rises = number(text(1)) > number(text(0));
	double lo = 0, hi = 1;
	for (int k = 0; k < 40; ++k) {
		const double mid = (lo + hi) / 2, shown = number(text(mid));
		if (shown == want)
			return float(mid);
		((shown < want) == rises ? lo : hi) = mid;
	}
	return float((lo + hi) / 2);
}

juce::AudioProcessorValueTreeState::ParameterLayout TB303Processor::createLayout()
{
	using namespace juce;
	auto number = [](const String &t) { return t.retainCharacters("-+.0123456789").getFloatValue(); };
	auto knob = [number](const char *id, const String &name, float def) {
		return std::make_unique<AudioParameterFloat>(
			ParameterID{id, 1}, name, NormalisableRange<float>(0.0f, 1.0f, 0.0f), def,
			AudioParameterFloatAttributes()
				.withStringFromValueFunction([](float v, int) { return knobText(v); })
				.withValueFromStringFunction([number](const String &t) { return jlimit(0.0f, 1.0f, number(t) / 10.0f); }));
	};
	std::vector<std::unique_ptr<RangedAudioParameter>> p;
	p.push_back(knob("tuning", "Tuning", 0.5f));
	p.push_back(knob("cutoff", "Cut Off Freq", 0.5f));
	p.push_back(knob("resonance", "Resonance", 0.5f));
	p.push_back(knob("envmod", "Env Mod", 0.5f));
	p.push_back(knob("decay", "Decay", 0.5f));
	p.push_back(knob("accent", "Accent", 0.5f));
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"volume", 1}, "Volume", NormalisableRange<float>(0.0f, 1.0f, 0.0f), 0.7f,
		AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float v, int) { return v < PowerSwitch::kOnFrom ? String("Off") : knobText(v); })
			.withValueFromStringFunction([number](const String &t) {
				return t.trim().equalsIgnoreCase("off") ? 0.0f : jlimit(0.0f, 1.0f, number(t) / 10.0f);
			})));
	p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"waveform", 1}, "Waveform", StringArray{"Saw", "Square"}, 0));
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"tempo", 1}, "Tempo", NormalisableRange<float>(0.0f, 1.0f, 0.0f), 0.42f,
		AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float v, int) { return String(tempoBpm(v), 1) + " BPM"; })
			.withValueFromStringFunction([](const String &t) { return rotationFor([](double v) { return String(tempoBpm(v), 1); }, t); })));
	p.push_back(std::make_unique<AudioParameterChoice>(
		ParameterID{kModeId, 1}, "Mode", StringArray{"Track Write", "Track Play", "Pattern Play", "Pattern Write"}, 2));
	p.push_back(std::make_unique<AudioParameterChoice>(
		ParameterID{kTrackId, 1}, "Track / Patt. Group",
		StringArray{"1 (I)", "2 (I)", "3 (II)", "4 (II)", "5 (III)", "6 (III)", "7 (IV)"}, 0));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"sync", 1}, "Sync to Host", false));
	// The service trimmers (SERVICE on the bar), as rotations; not automatable, as on the board.
	// Each one's text is what it alone sets, from its trimmed value.
	namespace tr = tb303::trims;
	const tr::Trims nominal = trimDefaults();
	auto trim = [](const char *id, const String &name, double def, std::function<String(double)> text) {
		return std::make_unique<AudioParameterFloat>(
			ParameterID{id, 1}, name, NormalisableRange<float>(0.0f, 1.0f, 0.0f), float(def),
			AudioParameterFloatAttributes()
				.withAutomatable(false)
				.withStringFromValueFunction([text](float v, int) { return text(double(v)); })
				.withValueFromStringFunction([text](const String &t) { return rotationFor(text, t); }));
	};
	p.push_back(trim("tm1", "TM1 Tempo", nominal.tm1, [](double v) { return String(8.3333 * tr::tempoRScale(v), 2) + " ms"; }));
	p.push_back(trim("tm2", "TM2 Int Clock", nominal.tm2, [](double v) { return String(1e3 * tr::irqSeconds(v), 2) + " ms"; }));
	p.push_back(trim("tm3", "TM3 VCF Freq", nominal.tm3, [](double v) { return String(1e3 / tr::tm3RingHz(v), 2) + " ms"; }));
	p.push_back(trim("tm4", "TM4 Tune", nominal.tm4, [](double v) {
		const double c = 1200 * std::log2(tr::iRef(v, 1) / tr::iRef(tr::kTm4Nominal, 1));
		return (c >= 0 ? "+" : "") + String(c, 1) + " cents";
	}));
	p.push_back(trim("tm5", "TM5 Width", nominal.tm5, [](double v) { return String(1 / tr::width(v), 3) + " V/oct"; }));
	p.push_back(trim("tm6", "TM6 CV", nominal.tm6, [](double v) { return String(5.3333 * tr::cvRef(v), 3) + " V"; }));
	topLaw(kModelVersion);
	NormalisableRange<float> top(kTopLowHz, kTopHighHz);
	top.setSkewForCentre(std::sqrt(kTopLowHz * kTopHighHz)); // even in octaves along the bar
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"fullcutoff", 1}, "Full Cut Off", top, kTopDefaultHz,
		AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float hz, int) { return String(hz / 1000, 2) + " kHz"; })
			.withValueFromStringFunction([](const String &s) {
				// "2.5 kHz", "2500 Hz", "2.5" (kHz below 100): what older scenes and sessions name.
				const double v = s.retainCharacters("0123456789.").getDoubleValue();
				return float(s.containsIgnoreCase("k") || v < 100 ? v * 1000 : v);
			})));
	// The unit on the bench (SERVICE, UNIT): which TB-303's parts. Last, so sessions and hosts that
	// count the parameters keep theirs; not automatable, as a unit isn't swapped mid-song.
	StringArray units;
	for (int u = 0; u < tb303::kUnitCount; ++u)
		units.add(tb303::unitDef(tb303::Unit(u)).name);
	p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"unit", 1}, "Unit", units, 0,
	                                                   AudioParameterChoiceAttributes().withAutomatable(false)));
	// SYNC: PATTERN, the pill's third setting ("sync" is HOST, and stays the switch it was). Not automatable: it changes the
	// latency.
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"patterns", 1}, "Notes Play Patterns", false, AudioParameterBoolAttributes().withAutomatable(false)));
	return {p.begin(), p.end()};
}

TB303Processor::TB303Processor(const juce::MemoryBlock *rom, lemus::Artwork artwork)
	: AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
	  m_params(*this, nullptr, "TB303", createLayout()), m_artwork(std::move(artwork))
{
	auto get = [this](const char *id) { return m_params.getRawParameterValue(id); };
	m_tuning = get("tuning");
	m_cutoff = get("cutoff");
	m_resonance = get("resonance");
	m_envMod = get("envmod");
	m_decay = get("decay");
	m_accent = get("accent");
	m_volume = get("volume");
	m_tempo = get("tempo");
	m_waveform = get("waveform");
	m_mode = get(kModeId);
	m_track = get(kTrackId);
	m_sync = get("sync");
	m_patterns = get("patterns");
	for (size_t i = 0; i < m_trims.size(); ++i)
		m_trims[i] = get(kTrimIds[i]);
	m_fullCutOff = get("fullcutoff");
	m_unit = get("unit");
	m_lastCal.fill(-1);
	for (auto &c : m_scope)
		c.assign(size_t(kScopeFrames), 0.0f);

	m_romOk = rom != nullptr && m_machine.setRom(static_cast<const uint8_t *>(rom->getData()), rom->getSize());
	m_machine.clearPatterns(); // no factory patterns: a new unit starts with every pattern cleared
	m_machine.powerOn();
	m_queue.reserve(64);
	startTimerHz(10);
}

void TB303Processor::renderVoice(float *out, int n, int at)
{
	const bool tap = at >= 0;
	float *s1 = tap ? m_tap[ScopeS1].data() + at : nullptr, *tp6 = tap ? m_tap[ScopeTp6].data() + at : nullptr;
	if (m_asleep) {
		juce::FloatVectorOperations::clear(out, n);
		if (tap) {
			juce::FloatVectorOperations::clear(s1, n);
			juce::FloatVectorOperations::clear(tp6, n);
		}
		return;
	}
	m_voice.render(out, n, s1, tp6);
	if (tap)
		return; // the scope is on: the VCO runs on, as on the board
	// Sleep once the gate is closed, the output has stayed under -120 dB for 100 ms, and the
	// envelopes haven't moved in that time: the MEG can take 4 s to empty at full DECAY, and the
	// accent sweep rests at about 3.2 V, not 0. Waking just carries on from the settled state.
	const auto range = juce::FloatVectorOperations::findMinAndMax(out, n);
	if (m_voiceGate || std::max(-range.getStart(), range.getEnd()) > 1e-6f) {
		m_quietSamples = 0;
		return;
	}
	const auto p = m_voice.probe();
	if (m_quietSamples == 0)
		m_quietFrom = p;
	m_quietSamples += n;
	if (m_quietSamples < int(0.1 * m_rate))
		return;
	// Model 4's MEG never quite reaches 0 (node E's current through the ENV MOD pot holds it ~20 mV up
	// while C62 creeps down to the diode string's knee, as in SPICE): under 0.25 V it counts as at
	// rest. Silent, it moves nothing heard, and the next note's attack refills C62 within 0.3 ms.
	const bool megMoving = std::abs(p.meg - m_quietFrom.meg) > 1e-4 &&
	                       (!m_voice.calibration().megCircuit || std::max(p.meg, m_quietFrom.meg) >= 0.25);
	if (megMoving || std::abs(p.accentSweep - m_quietFrom.accentSweep) > 1e-4 || std::abs(p.veg - m_quietFrom.veg) > 1e-9) {
		m_quietFrom = p; // still settling: watch the next 100 ms
		m_quietSamples = n;
		return;
	}
	m_asleep = true;
}

double TB303Processor::tempoBpm(double knob, double rScale)
{
	// Period proportional to (R_fixed + R_pot); TEMPO is 1M C-taper (reverse log), CW = fast.
	// R_fixed (R18 + TM1) is trimmed so full CW is 300 BPM; full CCW is 40 BPM.
	constexpr double rFixed = 1e6 * 40.0 / 260.0;
	constexpr double b = 32.11;
	const double x = 1 - std::clamp(knob, 0.0, 1.0);
	const double rPot = 1e6 * (std::pow(b, x) - 1) / (b - 1);
	return 300.0 * rFixed / (rFixed * rScale + rPot);
}

tb303::trims::Trims TB303Processor::trims() const
{
	const auto nominal = trimDefaults(modelVersion());
	const double def[6] = {nominal.tm1, nominal.tm2, nominal.tm3, nominal.tm4, nominal.tm5, nominal.tm6};
	double v[6];
	for (size_t i = 0; i < 6; ++i)
		v[i] = trimAtFactory(int(i)) ? def[i] : double(m_trims[i]->load());
	return {v[0], v[1], v[2], v[3], v[4], v[5]};
}

bool TB303Processor::trimAtFactory(int i) const
{
	const auto nominal = trimDefaults(modelVersion());
	const double def[6] = {nominal.tm1, nominal.tm2, nominal.tm3, nominal.tm4, nominal.tm5, nominal.tm6};
	return std::abs(double(m_trims[size_t(i)]->load()) - def[i]) < 1e-4;
}

void TB303Processor::setScopeOn(bool on)
{
	m_scopeOn = on;
}

void TB303Processor::readScope(int channel, float *dst, int n, uint32_t end) const
{
	n = juce::jlimit(0, kScopeFrames / 2, n);
	const auto &ring = m_scope[size_t(channel)];
	for (int i = 0; i < n; ++i)
		dst[i] = ring[size_t((end - uint32_t(n) + uint32_t(i)) & uint32_t(kScopeFrames - 1))];
}

juce::String TB303Processor::hzText(double hz)
{
	return hz >= 1000 ? juce::String(hz / 1000, 2) + " kHz" : juce::String(juce::roundToInt(hz)) + " Hz";
}

bool TB303Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void TB303Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_rate = sampleRate;
	for (auto &t : m_tap)
		t.assign(size_t(std::max(samplesPerBlock, 4096)), 0.0f);
	calibrationChanged();
	applyCalibration();
	m_voice.setControls(currentControls());
	m_voice.prepare(sampleRate);
	wake();
	m_heldFirst = m_heldCount = 0;
	m_samples = 0;
	m_latency = juce::roundToInt(kLatencySeconds * sampleRate);
	m_patternLate = tb303::PatternPlayer::late(sampleRate);
	timerCallback();
	m_follow.prepare(sampleRate);
	m_notes.prepare(sampleRate, m_patternLate);
	resetPatterns();
}

void TB303Processor::timerCallback() { setLatencySamples(m_latency + (patterns() ? m_patternLate : 0)); }

// Nothing plays from a note, and the panel is the user's.
void TB303Processor::resetPatterns()
{
	m_notes.reset();
	m_player.reset();
	m_player.drive(m_machine, m_panel, false, -1);
}

bool TB303Processor::calibrationChanged()
{
	bool changed = false;
	for (size_t i = 0; i < m_lastCal.size(); ++i) {
		const float v = i < 6 ? m_trims[i]->load() : i == 6 ? m_fullCutOff->load() : m_unit->load();
		changed = changed || v != m_lastCal[i];
		m_lastCal[i] = v;
	}
	return changed;
}

void TB303Processor::applyCalibration()
{
	const int model = modelVersion();
	tb303::Calibration c = tb303::unitCalibration(model);
	tb303::applyUnitParts(unit(), model, c);
	const auto t = trims();
	if (model >= 2 || t.tm3 != trimDefaults(model).tm3) // model 1: at its default TM3 is the unit's ring exactly
		c.vcfRingHz = tb303::trims::tm3RingHz(t.tm3);
	c.vcoScale = tb303::trims::vcoScale(t);
	c.tuneCents = tb303::trims::tuneCents(t);
	// At the measured unit's own top (model 2 on) FULL CUT OFF is the unit's law exactly.
	const float top = m_fullCutOff->load();
	c.cutoffTaperMid = model >= 2 && std::abs(top - kUnitTopHz) < 0.5f ? 0.0 : potMidForTop(top, model);
	m_voice.setCalibration(c);
	m_machine.setIrqSeconds(tb303::trims::irqSeconds(t.tm2));
	m_player.prepare(m_rate, tb303::trims::irqSeconds(t.tm2));
}

std::array<double, 4> TB303Processor::unitTrims(tb303::Unit u)
{
	namespace tr = tb303::trims;
	const auto d = trimDefaults(tb303::unitModel(u));
	if (u == tb303::Unit::Factory || u == tb303::factoryOfModel(tb303::unitModel(u))) // Factory, or as an older model had it
		return {d.tm3, d.tm4, d.tm5, double(kTopDefaultHz)};
	const auto &def = tb303::unitDef(u);
	const double tm5 = std::abs(def.octave - 2) < 1e-9 ? d.tm5 : tr::tm5For(def.octave);
	const double tm4 = def.tuneCents == 0 && tm5 == d.tm5 ? d.tm4 : tr::tm4For(def.tuneCents, tm5);
	return {tr::tm3For(1000 / def.ringMs), tm4, tm5, def.fullCutOffHz};
}

void TB303Processor::chooseUnit(tb303::Unit u)
{
	const auto t = unitTrims(u);
	auto set = [this](const char *id, float v01) {
		if (auto *p = m_params.getParameter(id)) {
			p->beginChangeGesture();
			p->setValueNotifyingHost(v01);
			p->endChangeGesture();
		}
	};
	auto *top = dynamic_cast<juce::RangedAudioParameter *>(m_params.getParameter("fullcutoff"));
	auto *un = dynamic_cast<juce::RangedAudioParameter *>(m_params.getParameter("unit"));
	set("unit", un->convertTo0to1(float(int(u))));
	set("tm3", float(t[0]));
	set("tm4", float(t[1]));
	set("tm5", float(t[2]));
	set("fullcutoff", top->convertTo0to1(float(t[3])));
}

tb303::Controls TB303Processor::currentControls() const
{
	tb303::Controls c;
	c.tuning = m_tuning->load();
	c.cutoff = m_cutoff->load();
	c.resonance = m_resonance->load();
	c.envMod = m_envMod->load();
	c.decay = m_decay->load();
	c.accent = m_accent->load();
	c.volume = m_volume->load();
	c.square = m_waveform->load() > 0.5f;
	return c;
}

void TB303Processor::setKey(tb303::Machine::Key k, bool down)
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_queue.push_back({int(k), down});
}

void TB303Processor::toggleRun()
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_queue.push_back({-1, true});
}

void TB303Processor::writePattern(int group, int section, int pattern, const std::vector<tb303::Machine::Step> &steps)
{
	m_machine.writePattern(group, section, pattern, steps);
	m_machine.powerOn();
}

void TB303Processor::handleMidi(const juce::MidiMessage &m)
{
	if (m_byNotes && (m.isNoteOnOrOff() || m.isAllNotesOff() || m.isAllSoundOff()))
		return; // (one held back from before SYNC was set to PATTERN)
	if (m.isNoteOn())
		m_midi.noteOn(m.getNoteNumber(), m.getVelocity());
	else if (m.isNoteOff())
		m_midi.noteOff(m.getNoteNumber());
	else if (m.isAllNotesOff() || m.isAllSoundOff())
		m_midi.allNotesOff();
	else if (m.isSustainPedalOn() || m.isSustainPedalOff())
		m_midi.setSustain(m.isSustainPedalOn());
	else if (m.isController()) {
		// Roland's TB-03 control map.
		const char *id = nullptr;
		switch (m.getControllerNumber()) {
		case 74: id = "cutoff"; break;
		case 71: id = "resonance"; break;
		case 12: id = "envmod"; break;
		case 75: id = "decay"; break;
		case 13: id = "decay"; break; // TB-3 map
		case 16: id = "accent"; break;
		case 104: id = "tuning"; break;
		case 11: id = "volume"; break;
		default: break;
		}
		if (id != nullptr)
			if (auto *p = m_params.getParameter(id))
				p->setValueNotifyingHost(float(m.getControllerValue()) / 127.0f);
	}
}

void TB303Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	// The plugin wrappers lock the processor they host: in the Lemus plugins that is the host
	// shell (host/LemusProcessor), which calls this directly. So this processor's own lock
	// (setStateInformation's board) is taken here.
	const juce::ScopedLock sl(getCallbackLock());
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	const int channels = buffer.getNumChannels();
	if (calibrationChanged()) {
		applyCalibration();
		wake();
	}
	// The scope taps this block, if it is on, the unit is on and the block fits them.
	const bool scope = m_scopeOn.load() && m_volume->load() >= PowerSwitch::kOnFrom && n <= int(m_tap[0].size());
	if (scope)
		wake();
	const auto controls = currentControls();
	const auto &was = m_lastControls;
	if (controls.tuning != was.tuning || controls.cutoff != was.cutoff || controls.resonance != was.resonance ||
	    controls.envMod != was.envMod || controls.decay != was.decay || controls.accent != was.accent ||
	    controls.volume != was.volume || controls.square != was.square) {
		m_lastControls = controls;
		wake();
	}
	m_voice.setControls(controls);

	// POWER SW: off, the unit is dark and silent and takes no keys or notes; on again, the CPU
	// starts afresh once its reset circuit lets it (pattern RAM is battery backed).
	const bool power = controls.volume >= PowerSwitch::kOnFrom;
	if (power != m_powered) {
		m_powered = power;
		if (power) {
			m_machine.switchOn();
		} else {
			m_internalRun = false;
			resetPatterns();
			m_midi.allNotesOff();
			m_midiActive = false;
			auto lines = m_machine.lines();
			lines.gate = lines.accent = lines.slide = false;
			m_voice.setLines(lines, m_machine.strobes());
			m_voiceGate = false;
			wake();
		}
	}
	if (!power) {
		// switched off: the notes held back are dropped, their controls still turn
		for (; m_heldCount > 0; --m_heldCount, m_heldFirst = (m_heldFirst + 1) % int(m_held.size())) {
			const auto &h = m_held[size_t(m_heldFirst)];
			const juce::MidiMessage m(h.data, int(h.size), 0.0);
			if (m.isController())
				handleMidi(m);
		}
		processPoweredOff(buffer, midi);
		m_samples += n;
		return;
	}

	if (patterns() != m_byNotes) {
		m_byNotes = !m_byNotes;
		resetPatterns();
		m_midi.allNotesOff();
		m_linesStale = true;
	}

	// Panel events
	{
		const juce::SpinLock::ScopedLockType lock(m_queueLock);
		for (const auto &e : m_queue) {
			if (e.key < 0)
				m_internalRun = !m_player.playing() && !m_internalRun; // (a note's pattern stops with the note)
			else
				m_panel.keys[size_t(e.key)] = e.down;
			if (e.key >= 0 && !m_byNotes)
				m_machine.setKey(tb303::Machine::Key(e.key), e.down);
		}
		m_queue.clear();
	}
	m_panel.mode = tb303::Machine::Mode(juce::jlimit(0, 3, int(m_mode->load())));
	m_panel.track = juce::jlimit(0, 6, int(m_track->load()));
	if (!m_byNotes) { // (else m_player turns them)
		m_machine.setMode(m_panel.mode);
		m_machine.setTrack(m_panel.track);
	}

	// Transport: with SYNC on HOST and the host playing, the host is the DIN sync source (host/DinClock.h).
	const bool syncOn = m_sync->load() > 0.5f && !m_byNotes;
	const double knobBpm = tempoBpm(m_tempo->load(), tb303::trims::tempoRScale(trims().tm1));
	m_follow.block(getPlayHead(), n, syncOn, isNonRealtime());
	if (m_byNotes)
		m_notes.block(getPlayHead(), n, isNonRealtime(), knobBpm);
	const int hold = m_latency + (m_byNotes ? m_patternLate : 0); // MIDI, held back by as much as the steps are late
	const double irqSamples = tb303::trims::irqSeconds(trims().tm2) * m_rate; // TM2: the firmware's polling
	const int syncGap = int(std::ceil(kSyncGap * irqSamples));
	const lemus::DinClock::Times syncTimes{int(kSyncStop * irqSamples), syncGap, syncGap, true};

	auto *out = buffer.getWritePointer(0);
	auto midiIt = midi.cbegin();
	int done = 0;
	bool linesDirty = n > 0 && std::exchange(m_linesStale, false); // a loaded board's lines to the voice
	for (int i = 0; i < n; ++i) {
		// MIDI at this sample, held back by the latency (the CPU's steps are as late, kLatencySeconds), but for a pattern's notes
		while (midiIt != midi.cend() && (*midiIt).samplePosition <= i) {
			if ((*midiIt).numBytes > 3) { // a SysEx is none of its own, and a MidiMessage of one takes memory
				linesDirty = true;
				++midiIt;
				continue;
			}
			const auto m = (*midiIt).getMessage();
			if (m_byNotes && (m.isNoteOnOrOff() || m.isAllNotesOff() || m.isAllSoundOff())) {
				if (!m.isNoteOnOrOff())
					m_notes.allOff();
				else if (m.isNoteOff())
					m_notes.off(m.getNoteNumber());
				else if (!m_machine.inReset())
					m_notes.on(m.getNoteNumber());
				++midiIt;
				continue;
			}
			if (m_heldCount < int(m_held.size())) {
				auto &h = m_held[size_t((m_heldFirst + m_heldCount++) % int(m_held.size()))];
				h.due = m_samples + i + hold;
				h.size = uint8_t(m.getRawDataSize());
				std::copy_n(m.getRawData(), h.size, h.data);
			} else {
				handleMidi(m);
				linesDirty = true;
			}
			++midiIt;
		}
		while (m_heldCount > 0 && m_held[size_t(m_heldFirst)].due <= m_samples + i) {
			const auto &h = m_held[size_t(m_heldFirst)];
			handleMidi(juce::MidiMessage(h.data, int(h.size), 0.0));
			m_heldFirst = (m_heldFirst + 1) % int(m_held.size());
			--m_heldCount;
			linesDirty = true;
		}
		// 24 ppqn clock, high for the first half of each period: the host's as DIN sync, or the
		// internal one, which runs while stopped too (the DIN jack only switches between them).
		// (just switched on, RUN and the clocks wait for the CPU, so it starts on one of the song's 16ths)
		const bool hadHost = m_follow.playing();
		m_din.next(m_follow, i, syncTimes, m_runLowSamples, !m_machine.inReset());
		const bool synced = m_follow.playing();
		if (synced && !hadHost)
			m_internalRun = false; // the host takes over; RUN/STOP resumes its own state afterwards
		if (m_byNotes) {
			using Do = lemus::PatternNotes::Do;
			const auto what = m_notes.next(i);
			if (what == Do::Stop)
				m_player.stop(m_notes.place());
			else if (what != Do::Nothing) {
				m_internalRun = false; // the note takes over from RUN/STOP, as the host does
				if (m_player.play(m_machine, m_panel, m_notes.pattern(), what == Do::Change, m_notes.place(), m_notes.per()))
					m_notes.starts();
			}
			m_panel.run = m_internalRun;
			m_player.drive(m_machine, m_panel, m_notes.dawPlays(), m_notes.place());
		}
		const bool played = m_byNotes && m_player.playing();
		const bool internalClock = m_clock.advance(1.0 / m_rate, knobBpm, m_internalRun);
		// SYNC on with the host stopped: the plug is in the DIN jack and its master sends no clock.
		const bool clock = played ? m_player.clock() : synced ? m_din.clock() : internalClock && (!syncOn || m_internalRun);
		const bool runLine = played ? m_player.run() : synced ? m_din.run() : m_internalRun;
		m_runLowSamples = runLine ? 0 : std::min(m_runLowSamples + 1, 1 << 20);
		m_machine.setRun(runLine);
		m_machine.setClock(clock);
		if (m_machine.tick(m_rate))
			linesDirty = true;
		if (scope) {
			m_tap[ScopeTp1][size_t(i)] = internalClock ? 6.0f : 0.0f; // 4013 on the 6 V rail
			m_tap[ScopeTp2][size_t(i)] = m_machine.tp2() ? 6.0f : 0.0f;
		}
		if (linesDirty) {
			if (i > done) {
				renderVoice(out + done, i - done, scope ? done : -1);
				done = i;
			}
			const bool midiHeld = m_midi.lines().gate;
			if (midiHeld)
				m_midiActive = true;
			else if (m_machine.lines().gate)
				m_midiActive = false;
			const auto &lines = m_midiActive ? m_midi.lines() : m_machine.lines();
			m_voice.setLines(lines, m_midiActive ? m_midi.triggers() : m_machine.strobes());
			m_voiceGate = lines.gate;
			wake();
			linesDirty = false;
		}
	}
	if (n > done)
		renderVoice(out + done, n - done, scope ? done : -1);
	if (scope) {
		const uint32_t w = m_scopeWrite.load(std::memory_order_relaxed);
		for (size_t ch = 0; ch < kScopeChannels; ++ch)
			for (int i = 0; i < n; ++i)
				m_scope[ch][size_t((w + uint32_t(i)) & uint32_t(kScopeFrames - 1))] = m_tap[ch][size_t(i)];
		m_scopeWrite.store(w + uint32_t(n), std::memory_order_release);
	}
	for (int ch = 1; ch < channels; ++ch)
		buffer.copyFrom(ch, 0, buffer, 0, 0, n);
	m_samples += n;

	Snapshot s;
	for (size_t l = 0; l < s.leds.size(); ++l)
		s.leds[l] = m_machine.led(tb303::Machine::Led(l));
	s.synced = m_follow.playing();
	const bool played = m_byNotes && m_player.playing();
	s.pattern = played ? m_player.pattern() : -1;
	s.running = s.synced || played || m_internalRun;
	s.leds[size_t(tb303::Machine::Led::Run)] = s.running ? 1.0f : 0.0f;
	s.bpm = played ? m_notes.bpm() : m_follow.bpm(knobBpm);
	s.lines = m_midiActive ? m_midi.lines() : m_machine.lines();
	s.probe = m_voice.probe();
	s.cvRef = tb303::trims::cvRef(trims().tm6);
	s.rate = m_rate;
	const juce::SpinLock::ScopedLockType lock(m_snapLock);
	m_snap = s;
}

void TB303Processor::processPoweredOff(juce::AudioBuffer<float> &buffer, const juce::MidiBuffer &midi)
{
	{
		const juce::SpinLock::ScopedLockType lock(m_queueLock);
		m_queue.clear();
	}
	for (const auto m : midi) // the controls still turn, CC 11 (VOLUME) included
		if (m.numBytes <= 3 && m.getMessage().isController())
			handleMidi(m.getMessage());
	m_follow.restart();
	m_din.stop();
	// The voice runs on unheard until it has settled and sleeps, so it is at rest when switched on.
	renderVoice(buffer.getWritePointer(0), buffer.getNumSamples());
	buffer.clear();

	Snapshot s; // every LED dark
	s.bpm = tempoBpm(m_tempo->load(), tb303::trims::tempoRScale(trims().tm1));
	s.lines = m_machine.lines();
	s.lines.gate = s.lines.accent = s.lines.slide = false;
	s.probe = m_voice.probe();
	s.cvRef = tb303::trims::cvRef(trims().tm6);
	s.rate = m_rate;
	s.powered = false;
	const juce::SpinLock::ScopedLockType lock(m_snapLock);
	m_snap = s;
}

TB303Processor::Snapshot TB303Processor::snapshot() const
{
	const juce::SpinLock::ScopedLockType lock(m_snapLock);
	return m_snap;
}

juce::AudioProcessorEditor *TB303Processor::createEditor()
{
	return new TB303Editor(*this);
}

void TB303Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", kModelVersion, nullptr);
	// The board as it is: pattern RAM, the CPU and its own RAM (the selected pattern, the mode it
	// is in), the latches. Without the ROM the CPU doesn't run: the board as the session left it.
	const auto ram = [this] {
		const juce::ScopedLock sl(getCallbackLock()); // between blocks: not a CPU half way through an instruction
		return m_machine.saveState();
	}();
	state.setProperty("machine", juce::Base64::toBase64(ram.data(), ram.size()), nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void TB303Processor::setStateInformation(const void *data, int sizeInBytes)
{
	if (auto xml = getXmlFromBinary(data, sizeInBytes)) {
		if (!xml->hasTagName(m_params.state.getType()))
			return;
		auto tree = juce::ValueTree::fromXml(*xml);
		const juce::String machine = tree.getProperty("machine").toString();
		tree.removeProperty("machine", nullptr);
		const int model = juce::jlimit(1, kModelVersion, int(tree.getProperty("model", 1)));
		tree.removeProperty("model", nullptr);
		// Saved with Factory by an older model: that model's Factory row, so it keeps its sound (a
		// session from before UNIT has no "unit": Factory).
		if (model < kModelVersion) {
			auto unit = tree.getChildWithProperty("id", "unit");
			if (!unit.isValid()) {
				unit = juce::ValueTree("PARAM");
				unit.setProperty("id", "unit", nullptr);
				unit.setProperty("value", 0, nullptr);
				tree.appendChild(unit, nullptr);
			}
			if (juce::roundToInt(double(unit.getProperty("value", 0))) == int(tb303::Unit::Factory))
				unit.setProperty("value", int(tb303::factoryOfModel(model)), nullptr);
		}
		if (!tree.getChildWithProperty("id", "patterns").isValid()) { // from before SYNC: PATTERN
			juce::ValueTree off("PARAM");
			off.setProperty("id", "patterns", nullptr);
			off.setProperty("value", 0, nullptr);
			tree.appendChild(off, nullptr);
		}
		m_params.replaceState(tree);
		if (juce::PluginHostType::getPluginLoadedAs() == wrapperType_Standalone) // the app has no transport to follow: no SYNC: HOST
			m_params.getParameter("sync")->setValueNotifyingHost(0.0f);
		// A session loads switched on, as a 303 that has been on a while: the board as it was
		// saved, CPU included, so it keeps its selected pattern. Only the POWER switch runs the
		// power-on. Hosts load a state while playing: not in the middle of a block.
		juce::MemoryOutputStream mo;
		if (machine.isNotEmpty() && juce::Base64::convertFromBase64(mo, machine)) {
			const auto *p = static_cast<const uint8_t *>(mo.getData());
			const juce::ScopedLock sl(getCallbackLock());
			m_panel.mode = tb303::Machine::Mode(juce::jlimit(0, 3, int(m_mode->load())));
			m_panel.track = juce::jlimit(0, 6, int(m_track->load()));
			resetPatterns();
			m_machine.loadState(std::vector<uint8_t>(p, p + mo.getDataSize()));
			m_machine.lightLeds(); // (PATTERN reads the mode the board is in from them)
			m_internalRun = false;
			m_linesStale = true;
			if (m_volume->load() >= PowerSwitch::kOnFrom)
				m_powered = true;
		}
		timerCallback(); // the latency with SYNC as loaded
	}
}
