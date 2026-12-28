// tb303render: renders test specs (tools/compare/specs/*.json) through the voice model.
//
//   tb303render SPEC.json [SPEC.json ...] [--out DIR] [--rate 44100] [--only NAME,NAME] [--unit]
//              [--model N] [--cal vcfRingHz=400 --cal q21Beta=600 --cal q21TailmA=0.45 ...] [--top HZ]
//   tb303render --fullcutoff [--unit] [--cal ...] [--top HZ]     print how high CUT OFF reaches, Hz
//   --unitfit N: a unit on the bench as the plugin's UNIT row puts it there (core/units.h, 0 Factory):
//   the unit's model (Factory vN's N, else the latest; --model overrides), its parts, and its trims (TM3's ring, FULL CUT OFF read at the factory's
//   TM3, TM4, TM5). Factory is at the service notes' trims, as the plugin ships.
//
// The voice starts from the schematic's nominal values (tb303::Calibration's defaults); --unit
// starts from the plugin's unit instead (tb303::unitCalibration(), as of model version --model, the
// latest unless given). --cal then overrides.
//
// The spec format: lines at "bpm" and "lpb", notes with "line", "note" ("C-3", "D#2"), "len" in lines,
// "accent", "slide", optional "vel"; "params" are pot positions 0-1. Notes go through the
// same MidiDriver as the plugin (velocity >= 100 accents, overlapping notes slide), with the
// slid note held until the next one starts.
//
// A note's "phase" (0-1, or --phase for every note without one) sets where the free-running VCO's
// cycle stands shortly before the note starts (Voice::setVcoPhase), so a render can meet a recording's
// note at the same point of the cycle: the click a note starts with depends on it, and on the unit it
// is chance. It is set up to 20 ms before the note, halfway into the gap after the note before, so
// the filter has settled by the time the VCA opens; a note slid into, or one touching the note before
// it (a gap under 2 ms), is left as it comes. A note's "shift" (ms) moves it, and its phase, by that much:
// a recorded note's own timing.
#include "tb303/core/midi.h"
#include "tb303/core/units.h"
#include "tb303/core/voice.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>
#include <map>

namespace {

int parseNote(const juce::String &s)
{
	// "C-3" / "C#3" / "Db3": Onyx Tracker's names, where C-3 is MIDI 48.
	static const char *names = "C D EF G A B";
	const juce::juce_wchar letter = juce::CharacterFunctions::toUpperCase(s[0]);
	int semi = -1;
	for (int i = 0; i < 12; ++i)
		if (names[i] == letter)
			semi = i;
	if (semi < 0)
		return -1;
	int pos = 1;
	if (s[pos] == '#')
		++semi, ++pos;
	else if (s[pos] == 'b')
		--semi, ++pos;
	else if (s[pos] == '-')
		++pos;
	const int octave = s.substring(pos).getIntValue();
	return 12 * (octave + 1) + semi;
}

struct Event {
	double time;
	int order; // at equal times: note-ons of later notes before note-offs (as Onyx sends them)
	bool on;
	int note, velocity;
	double phase = -1; // >= 0: not a note but the VCO's phase set here (Voice::setVcoPhase)
};

double g_phase = -1; // --phase: every note's, where the spec gives none

tb303::Calibration g_cal; // --cal NAME=VALUE overrides

bool render(const juce::var &spec, const juce::File &outDir, double rate)
{
	const juce::String name = spec["name"].toString();
	if (name.isEmpty()) { // its file would be ".wav"
		std::fprintf(stderr, "a spec without a name\n");
		return false;
	}
	const double bpm = spec.getProperty("bpm", 120.0);
	const double lpb = spec.getProperty("lpb", 4.0);
	const double lineSec = 60.0 / bpm / lpb;

	tb303::Controls c;
	const auto params = spec["params"];
	auto knob = [&](const char *id, double def) { return double(params.getProperty(id, def)); };
	c.tuning = knob("tuning", 0.5);
	c.cutoff = knob("cutoff", 0.5);
	c.resonance = knob("resonance", 0.5);
	c.envMod = knob("envmod", 0.5);
	c.decay = knob("decay", 0.5);
	c.accent = knob("accent", 0.5);
	c.volume = knob("volume", 0.6);
	c.square = knob("waveform", 0) > 0.5;

	// Notes in time order; a slid note is held to the start of the next one.
	std::vector<juce::var> notes;
	if (auto *arr = spec["notes"].getArray())
		for (auto &n : *arr)
			notes.push_back(n);
	std::stable_sort(notes.begin(), notes.end(), [](const juce::var &a, const juce::var &b) {
		return double(a["line"]) < double(b["line"]);
	});
	std::vector<Event> events;
	double lastLine = spec.getProperty("lines", 0.0);
	for (size_t i = 0; i < notes.size(); ++i) {
		const auto &n = notes[i];
		const double start = n["line"];
		double end = start + double(n.getProperty("len", 1.0));
		if (bool(n.getProperty("slide", false)) && i + 1 < notes.size())
			end = std::max(end, double(notes[i + 1]["line"]));
		const int vel = n.hasProperty("vel") ? int(n["vel"]) : bool(n.getProperty("accent", false)) ? 127 : 64;
		const int note = parseNote(n["note"].toString());
		const double shift = double(n.getProperty("shift", 0.0)) / 1000;
		events.push_back({start * lineSec + shift, -int(i), true, note, vel});
		// A slide holds its key until the next note's own (shifted) start: with only its own shift, a next note
		// recorded later than this one let the key go first, and the slide played as a new note (2026-12-19,
		// Adolf's S1 takes: 8 of their 22 slides).
		double off = end * lineSec + shift;
		if (bool(n.getProperty("slide", false)) && i + 1 < notes.size())
			off = std::max(off, double(notes[i + 1]["line"]) * lineSec + double(notes[i + 1].getProperty("shift", 0.0)) / 1000);
		events.push_back({off, 1 << 20, false, note, 0});
		const double phase = n.hasProperty("phase") ? double(n["phase"]) : g_phase;
		if (phase >= 0) {
			bool legato = false;
			double gap = 1e9;
			if (i > 0) {
				const auto &p = notes[i - 1];
				const double pEnd = double(p["line"]) + double(p.getProperty("len", 1.0));
				legato = bool(p.getProperty("slide", false)) || pEnd > start;
				gap = (start - pEnd) * lineSec;
			}
			if (!legato && gap >= 0.002) {
				Event e{start * lineSec + shift - std::min(0.02, gap / 2), -(1 << 20), false, -1, 0};
				e.phase = phase;
				events.push_back(e);
			}
		}
		lastLine = std::max(lastLine, end);
	}
	std::stable_sort(events.begin(), events.end(), [](const Event &a, const Event &b) {
		return a.time != b.time ? a.time < b.time : a.order < b.order;
	});

	tb303::Voice voice;
	voice.setCalibration(g_cal);
	voice.prepare(rate);
	voice.setControls(c);
	tb303::MidiDriver midi;

	const double tail = 2.5;
	const int total = int((lastLine * lineSec + tail) * rate);
	juce::AudioBuffer<float> buffer(1, total);
	float *out = buffer.getWritePointer(0);
	size_t next = 0;
	int pos = 0;
	while (pos < total) {
		while (next < events.size() && int(events[next].time * rate) <= pos) {
			const auto &e = events[next++];
			if (e.phase >= 0) {
				voice.setVcoPhase(e.phase);
				continue;
			}
			if (e.on)
				midi.noteOn(e.note, e.velocity);
			else
				midi.noteOff(e.note);
			voice.setLines(midi.lines(), midi.triggers());
		}
		int end = next < events.size() ? std::min(total, int(events[next].time * rate)) : total;
		if (end <= pos)
			end = pos + 1;
		voice.render(out + pos, end - pos);
		pos = end;
	}

	const juce::File file = outDir.getChildFile(name + ".wav");
	file.deleteFile();
	juce::WavAudioFormat wav;
	std::unique_ptr<juce::OutputStream> stream(file.createOutputStream());
	if (stream == nullptr)
		return false;
	std::unique_ptr<juce::AudioFormatWriter> writer(
		wav.createWriterFor(stream.get(), rate, 1, 32, {}, 0));
	if (writer == nullptr)
		return false;
	stream.release();
	writer->writeFromAudioSampleBuffer(buffer, 0, total);
	std::printf("%s\n", file.getFullPathName().toRawUTF8());
	return true;
}

} // namespace

int main(int argc, char **argv)
{
	juce::File outDir = juce::File::getCurrentWorkingDirectory();
	double rate = 44100;
	juce::StringArray only, specs, overrides;
	double topHz = 0;
	bool printTop = false, unit = false;
	int unitFit = -1;
	int model = 0; // 0: the latest, or with --unitfit the unit's own (tb303::unitModel)
	for (int i = 1; i < argc; ++i) {
		const juce::String a(argv[i]);
		if (a == "--out" && i + 1 < argc)
			outDir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[++i]);
		else if (a == "--rate" && i + 1 < argc)
			rate = juce::String(argv[++i]).getDoubleValue();
		else if (a == "--only" && i + 1 < argc)
			only.addTokens(argv[++i], ",", "");
		else if (a == "--unit")
			unit = true;
		else if (a == "--unitfit" && i + 1 < argc)
			unitFit = juce::String(argv[++i]).getIntValue(), unit = true;
		else if (a == "--model" && i + 1 < argc)
			model = juce::String(argv[++i]).getIntValue();
		else if (a == "--cal" && i + 1 < argc)
			overrides.add(argv[++i]); // e.g. --cal q21Beta=600 --cal vcfRingHz=400
		else if (a == "--top" && i + 1 < argc)
			topHz = juce::String(argv[++i]).getDoubleValue(); // the plugin's FULL CUT OFF: sets cutoffTaperMid
		else if (a == "--phase" && i + 1 < argc)
			g_phase = juce::String(argv[++i]).getDoubleValue();
		else if (a == "--fullcutoff")
			printTop = true;
		else if (a.startsWith("-")) {
			std::fprintf(stderr, "unknown option %s\n", argv[i]);
			return 2;
		} else
			specs.add(a);
	}
	if (model <= 0)
		model = unitFit >= 0 ? tb303::unitModel(tb303::Unit(std::clamp(unitFit, 0, tb303::kUnitCount - 1))) : tb303::kLatestModel;
	if (unit)
		g_cal = tb303::unitCalibration(model);
	if (unitFit >= 0) {
		const auto u = tb303::Unit(std::clamp(unitFit, 0, tb303::kUnitCount - 1));
		const auto &d = tb303::unitDef(u);
		// FULL CUT OFF as the plugin reads it: the pot law that gives it at the factory's TM3 (2.0 ms), on
		// the model's unit without this unit's parts (the plugin's potMidForTop: its CUT OFF track ends move
		// the reading, and a unit's are its own).
		auto law = g_cal;
		law.vcfRingHz = 500;
		double lo = 0.003, hi = 0.6;
		for (int it = 0; it < 50; ++it) {
			law.cutoffTaperMid = std::sqrt(lo * hi);
			(tb303::fullCutOffHz(law) > d.fullCutOffHz ? lo : hi) = law.cutoffTaperMid;
		}
		tb303::applyUnitParts(u, model, g_cal);
		g_cal.cutoffTaperMid = law.cutoffTaperMid;
		g_cal.vcfRingHz = 1000 / d.ringMs;
		g_cal.tuneCents = d.tuneCents;
		g_cal.vcoScale = std::log2(d.octave);
	}
	for (const auto &kv : overrides) {
		const auto key = kv.upToFirstOccurrenceOf("=", false, false);
		const double v = kv.fromFirstOccurrenceOf("=", false, false).getDoubleValue();
		if (key == "vcfRingHz") g_cal.vcfRingHz = v;
		else if (key == "vcaPnpNodePf") g_cal.vcaPnpNodePf = v;
		else if (key == "vcaNpnNodePf") g_cal.vcaNpnNodePf = v;
		else if (key == "vcaNodeLeakGOhm") g_cal.vcaNodeLeakGOhm = v;
		else if (key == "q21Beta") g_cal.q21Beta = v;
		else if (key == "q21TailmA") g_cal.q21TailmA = v;
		else if (key == "tuningRangeCents") g_cal.tuningRangeCents = v;
		else if (key == "megPeakV") g_cal.megPeakV = v;
		else if (key == "decayPotOhms") g_cal.decayPotOhms = v;
		else if (key == "megCapUF") g_cal.megCapUF = v;
		else if (key == "taperAMid") g_cal.taperAMid = v;
		else if (key == "taperAShape") g_cal.taperAShape = v;
		else if (key == "decayTaperMid") g_cal.decayTaperMid = v;
		else if (key == "cutoffTaperMid") g_cal.cutoffTaperMid = v;
		else if (key == "envModTaperMid") g_cal.envModTaperMid = v;
		else if (key == "envModKnee") g_cal.envModKnee = v;
		else if (key == "envModTaperShape") g_cal.envModTaperShape = v;
		else if (key == "decayTaperShape") g_cal.decayTaperShape = v;
		else if (key == "pin1ShiftV") g_cal.pin1ShiftV = v;
		else if (key == "vcaSwing") g_cal.vcaSwing = v;
		else if (key == "vcaSatV") g_cal.vcaSatV = v;
		else if (key == "c13UF") g_cal.c13UF = v;
		else if (key == "c11UF") g_cal.c11UF = v;
		else if (key == "r45Ohms") g_cal.r45Ohms = v;
		else if (key == "c10UF") g_cal.c10UF = v;
		else if (key == "r119Ohms") g_cal.r119Ohms = v;
		else if (key == "r120Ohms") g_cal.r120Ohms = v;
		else if (key == "vr4bOhms") g_cal.vr4bOhms = v;
		else if (key == "resDialLow") g_cal.resDialLow = v;
		else if (key == "resDialHigh") g_cal.resDialHigh = v;
		else if (key == "accentDialLow") g_cal.accentDialLow = v;
		else if (key == "cutoffDialLow") g_cal.cutoffDialLow = v;
		else if (key == "cutoffDialStart") g_cal.cutoffDialStart = v;
		else if (key == "cutoffStopTrack") g_cal.cutoffStopTrack = v;
		else if (key == "megCircuit") g_cal.megCircuit = int(v);
		else if (key == "ladderIMax") g_cal.ladderIMax = v;
		else if (key == "resLossI") g_cal.resLossI = v;
		else if (key == "r72Ohms") g_cal.r72Ohms = v;
		else if (key == "r63Ohms") g_cal.r63Ohms = v;
		else if (key == "resTrackMax") g_cal.resTrackMax = v;
		else if (key == "resWiperLoads") g_cal.resWiperLoads = int(v);
		else if (key == "converterCircuit") g_cal.converterCircuit = int(v);
		else if (key == "q12BiasNode") g_cal.q12BiasNode = int(v);
		else if (key == "resetCarried") g_cal.resetCarried = int(v);
		else if (key == "vcaNoiseNv") g_cal.vcaNoiseNv = v;
		else if (key == "cutoffDialHigh") g_cal.cutoffDialHigh = v;
		else if (key == "cutoffKnee") g_cal.cutoffKnee = v;
		else if (key == "cutoffTaperShape") g_cal.cutoffTaperShape = v;
		else if (key == "r47Ohms") g_cal.r47Ohms = v;
		else if (key == "envModDialLow") g_cal.envModDialLow = v;
		else if (key == "envModDialHigh") g_cal.envModDialHigh = v;
		else if (key == "decayDialLow") g_cal.decayDialLow = v;
		else if (key == "decayDialHigh") g_cal.decayDialHigh = v;
		else if (key == "accentDialHigh") g_cal.accentDialHigh = v;
		else if (key == "vcoScale") g_cal.vcoScale = v;
		else if (key == "tuneCents") g_cal.tuneCents = v;
		else {
			std::fprintf(stderr, "unknown calibration %s\n", key.toRawUTF8());
			return 2;
		}
	}
	if (topHz > 0) {
		// CUT OFF's share of its track at mid rotation that puts full CUT OFF at topHz (it falls as the share rises).
		double lo = 0.003, hi = 0.6;
		for (int it = 0; it < 50; ++it) {
			g_cal.cutoffTaperMid = std::sqrt(lo * hi);
			(tb303::fullCutOffHz(g_cal) > topHz ? lo : hi) = g_cal.cutoffTaperMid;
		}
	}
	if (printTop) {
		std::printf("%.1f Hz (cutoffTaperMid %.6g)\n", tb303::fullCutOffHz(g_cal), g_cal.cutoffTaperMid);
		return 0;
	}
	if (specs.isEmpty()) {
		std::fprintf(stderr, "usage: tb303render SPEC.json [...] [--out DIR] [--rate HZ] [--only NAME,...] [--unit] [--cal NAME=VALUE]\n");
		return 2;
	}
	outDir.createDirectory();
	for (const auto &path : specs) {
		const auto json = juce::JSON::parse(juce::File::getCurrentWorkingDirectory().getChildFile(path));
		std::vector<juce::var> list;
		if (auto *arr = json.getArray())
			list.assign(arr->begin(), arr->end());
		else
			list.push_back(json);
		for (const auto &spec : list) {
			if (!only.isEmpty()) {
				bool match = false;
				for (auto &o : only)
					match |= spec["name"].toString().contains(o);
				if (!match)
					continue;
			}
			if (!render(spec, outDir, rate))
				return 1;
		}
	}
	return 0;
}
