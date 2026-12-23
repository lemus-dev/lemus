// tb303blocks: one block of the voice model on its own, for comparison with a SPICE simulation
// of the same block (tools/spice/compare_*.py). It compiles core/voice.cpp into itself to reach
// the model's internals; the plugin and the other tools link the core library as usual.
//
//   tb303blocks vco FREQ SECONDS FROM OUT.txt
//   tb303blocks vcf INPUT FREQ AMP IF RES BETA TAILMA SECONDS FROM OUT.txt
//   tb303blocks iff CUTOFF ENVMOD RES CAL
//   tb303blocks env CAL KNOBS NOTES SECONDS OUT.txt
//   tb303blocks out INPUT FREQ AMP IABC RES VOLUME SECONDS FROM OUT.txt
//   tb303blocks voice CAL KNOBS saw|square NOTE NOTES SECONDS OUT.txt
//   tb303blocks raw MODE OUT.bin A,B,...
//
// The circuit is the latest model's (its flags in core/voice.h's unitCalibration) with the data-sheet calibration;
// TB303_CIRCUIT=3 runs models 1-3's.
//
// vco: the saw core and the Q8 square shaper at the VCO rate, loaded by the VCF input network as
//   with WAVEFORM on square. Writes "t saw square" rows from FROM seconds on, and prints the
//   voltage across C17 at the end (the SPICE run starts it there).
// vcf: the VCF input network and the filter (ladder, Q21 output amplifier, resonance loop) at
//   the internal rate, with ladder current IF (A), RESONANCE at RES, and Q21's beta and tail
//   current (mA) as given. INPUT is the voltage on the VCO side of R62: "saw" or "square" (the
//   VCO at FREQ, as Voice::render runs it), "sine" (8.2 V + AMP sin), or "impulse" (8.2 V plus
//   AMP for one sample at FROM). Writes "t in vcfout" rows (VCF OUT after C14) from FROM on.
// iff: the ladder current at rest for the given knobs and calibration ("service").
// env: the control circuits (gate conditioning, MEG, accent, sweep, VEG, cutoff converter) at the
//   host rate for a note list. KNOBS = "cutoff,resonance,envmod,decay,accent"; NOTES =
//   "on,off,accent;..." in seconds (accent 0/1; it is latched from each note's start to the next).
//   Prints the pot fractions and TM3 the SPICE run needs, then writes rows
//   "t gate_int meg i_abc sweep_wiper i_ladder c42" (C42: the VEG capacitor, Q31's base).
// out: the VCA (both input branches, the BA662) and the output stage at the internal rate, fed
//   VCF OUT as INPUT "sine" (AMP sin) or "impulse" (AMP for one sample at FROM), with I_ABC (A),
//   RESONANCE (the wiper is VCF OUT times the loaded pot fraction, as in the VCF) and VOLUME.
//   Writes "t vcfout output vca" rows (the mixer output, AC; the BA662's output, pin 8, AC) from
//   FROM on.
// voice: the whole voice through Voice's public interface at 44.1 kHz, as the plugin runs it,
//   with KNOBS = "cutoff,resonance,envmod,decay,accent,volume", the DAC code NOTE held and NOTES
//   as for env. Prints what the SPICE run needs (pot fractions, TM3, the VCO's frequency, the
//   output's latency in samples), then writes "t jack" rows: the OUTPUT jack voltage.
// raw: a block with its output as raw doubles, for tools/spice/suite.py (its calls say what each mode takes).
#include "tb303/core/voice.cpp"

#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

// The circuit under test: the latest model's flags over the data-sheet calibration (Calibration's defaults), or
// models 1-3's with TB303_CIRCUIT=3.
void useCircuit(tb303::Voice::Impl &v)
{
	const char *e = std::getenv("TB303_CIRCUIT");
	const auto c = tb303::unitCalibration(e != nullptr ? std::atoi(e) : tb303::kLatestModel);
	v.cal.megCircuit = c.megCircuit;
	v.cal.resWiperLoads = c.resWiperLoads;
	v.cal.converterCircuit = c.converterCircuit;
	v.cal.q12BiasNode = c.q12BiasNode;
	v.cal.resetCarried = c.resetCarried;
	v.applyCalibration();
}

// Q18's ~98k through C15 and the VCA's R122 through C22 on RESONANCE's wiper: its share of VCF OUT at a frequency.
double wiperShare(double hz, double kr)
{
	const std::complex<double> w(0, 2 * tb303::kPi * hz);
	const auto y = 1.0 / (1.0 / (w * 1e-6) + 98e3) + 1.0 / (1.0 / (w * 10e-9) + 102.2e3);
	return std::abs(kr / (1.0 + kr * (1 - kr) * 50e3 * y));
}

// The control circuits at rest with these knobs, as SPICE's operating point has them: C13 takes ~0.1 s a time
// constant from where a new voice puts it, and 25 mV of it is 40 cents of cutoff.
void settle(tb303::Voice::Impl &v, const tb303::Controls &k)
{
	for (long i = 0; i < long(3 * v.fsc); ++i)
		v.controlStep(k, tb303::CpuLines(), false);
}

int vco(int argc, char **argv)
{
	if (argc != 6)
		return 2;
	const double freq = std::atof(argv[2]), seconds = std::atof(argv[3]), from = std::atof(argv[4]);
	FILE *out = std::fopen(argv[5], "w");
	if (out == nullptr)
		return 1;
	tb303::Voice::Impl v;
	v.setRates(176400, 44100);
	v.vCv = 2.75 + std::log2(freq / 110.0);
	const long n = long(seconds * v.fsv);
	for (long i = 0; i < n; ++i) {
		const double t = i * v.hv;
		const double saw = v.sawStep();
		const double sq = v.squareStep(saw, true);
		// VCF input network, as Voice::render runs it (here at the VCO rate).
		v.c17 += v.hv / 1e-6 * (sq - tb303::kVref - v.c17) / 222.2e3;
		if (t >= from)
			std::fprintf(out, "%.9f %.6f %.6f\n", t, saw, sq);
	}
	std::fclose(out);
	std::printf("c17 %.4f\n", v.c17);
	return 0;
}

int vcf(int argc, char **argv)
{
	if (argc != 12 && argc != 13)
		return 2;
	const std::string input = argv[2];
	const double freq = std::atof(argv[3]), amp = std::atof(argv[4]), iF = std::atof(argv[5]), res = std::atof(argv[6]);
	const double seconds = std::atof(argv[9]), from = std::atof(argv[10]);
	FILE *out = std::fopen(argv[11], "w");
	if (out == nullptr)
		return 1;
	tb303::Voice::Impl v;
	v.setRates(176400, 44100);
	v.cal.q21Beta = std::atof(argv[7]);
	v.cal.q21TailmA = std::atof(argv[8]);
	useCircuit(v);
	if (argc == 13)
		v.ampGain *= std::atof(argv[12]); // experiment: scale Q21's gain (output and loop)
	v.vCv = 2.75 + std::log2(std::max(freq, 1.0) / 110.0);
	const bool square = input == "square";
	// Start C17 charged to the input's mean, as the SPICE operating point does.
	const double mean = input == "saw" || input == "square" ? 0.5 * (decltype(v)::kSawTop + decltype(v)::kSawBottom) : 8.2;
	v.c17 = mean - tb303::kVref;
	const long n = long(seconds * v.fs);
	const long kick = long(from * v.fs);
	for (long i = 0; i < n; ++i) {
		const double t = i * v.h;
		double osc;
		if (input == "saw" || input == "square") {
			for (int o = 0; o < 2; ++o) {
				const double saw = v.sawStep();
				const double sq = v.squareStep(saw, square);
				v.vcoBuf[o] = float(square ? sq : saw);
			}
			osc = v.vcoDown.process(v.vcoBuf);
		} else if (input == "sine") {
			osc = 8.2 + amp * std::sin(2 * tb303::kPi * freq * t);
		} else {
			osc = 8.2 + (i == kick ? amp : 0.0);
		}
		v.vcfStep(v.inputStep(osc), iF, res);
		v.vcaStep(1e-6); // C22, one of the wiper's loads, charges through the VCA's input
		if (t >= from)
			std::fprintf(out, "%.9f %.6f %.9f\n", t, osc, v.vcfOut);
	}
	std::fclose(out);
	return 0;
}

int iff(int argc, char **argv)
{
	if (argc != 6)
		return 2;
	tb303::Voice::Impl v;
	v.setRates(176400, 44100);
	useCircuit(v);
	tb303::Controls k;
	k.cutoff = std::atof(argv[2]);
	k.envMod = std::atof(argv[3]);
	k.resonance = std::atof(argv[4]);
	k.decay = 0;
	k.accent = 0;
	tb303::CpuLines lines;
	for (int i = 0; i < 44100; ++i)
		v.controlStep(k, lines, false);
	std::printf("%.6e\n", v.ifNow);
	return 0;
}

std::vector<double> numbers(const std::string &s, char sep)
{
	std::vector<double> v;
	size_t a = 0;
	while (a <= s.size()) {
		const size_t b = s.find(sep, a);
		v.push_back(std::atof(s.substr(a, b == std::string::npos ? std::string::npos : b - a).c_str()));
		if (b == std::string::npos)
			break;
		a = b + 1;
	}
	return v;
}

int env(int argc, char **argv)
{
	if (argc != 7)
		return 2;
	tb303::Voice::Impl v;
	const double fs = 44100;
	v.setRates(176400, fs);
	useCircuit(v);
	const auto kn = numbers(argv[3], ',');
	tb303::Controls k;
	k.cutoff = kn.at(0);
	k.resonance = kn.at(1);
	k.envMod = kn.at(2);
	k.decay = kn.at(3);
	k.accent = kn.at(4);
	struct Note {
		double on, off;
		bool accent;
	};
	std::vector<Note> notes;
	{
		const std::string all = argv[4];
		size_t a = 0;
		while (a < all.size()) {
			size_t b = all.find(';', a);
			if (b == std::string::npos)
				b = all.size();
			const auto n = numbers(all.substr(a, b - a), ',');
			notes.push_back({n.at(0), n.at(1), n.at(2) > 0.5});
			a = b + 1;
		}
	}
	const double seconds = std::atof(argv[5]);
	FILE *out = std::fopen(argv[6], "w");
	if (out == nullptr)
		return 1;
	std::printf("tcut=%.6f tenv=%.6f tdec=%.6f xacc=%.6f wres=%.6f tm3=%.1f\n", tb303::taperA(k.cutoff), tb303::taperA(k.envMod),
	            tb303::taperA(k.decay), tb303::taperB(k.accent), tb303::taperB(k.resonance), v.tm3);
	// The model's own pot fractions under its calibration (its laws, knees and DECAY pot), for a SPICE run
	// that puts the pots where the model has them.
	{
		const auto &c = v.cal;
		std::printf("mtcut=%.6f mtenv=%.6f mtdec=%.6f\n",
		            tb303::taperA(k.cutoff, c.cutoffTaperMid > 0 ? c.cutoffTaperMid : c.taperAMid, c.cutoffTaperShape >= 0 ? c.cutoffTaperShape : c.taperAShape, c.cutoffKnee),
		            tb303::taperA(k.envMod, v.envModMid(), v.envModShape(), c.envModKnee),
		            c.decayPotOhms / 1e6 * tb303::taperA(k.decay, c.decayTaperMid, c.decayTaperShape));
	}
	tb303::CpuLines lines;
	settle(v, k);
	for (long i = 0; i < long(seconds * fs); ++i) {
		const double t = i / fs;
		bool gate = false, accent = false;
		for (size_t n = 0; n < notes.size(); ++n) {
			gate = gate || (t >= notes[n].on && t < notes[n].off);
			const double next = n + 1 < notes.size() ? notes[n + 1].on : 1e9;
			if (t >= notes[n].on - 0.001 && t < next - 0.001)
				accent = notes[n].accent;
		}
		lines.gate = gate;
		lines.accent = accent;
		v.controlStep(k, lines, false);
		std::fprintf(out, "%.6f %.5f %.5f %.4e %.5f %.4e %.5f %.6f %.6f %.6f %.6f\n", t, v.gateInt, v.meg, v.iAbcNow, v.sweepWiper, v.ifNow,
		             v.c42, v.vSum, v.nodeE, v.c62, v.v55);
	}
	std::fclose(out);
	return 0;
}

int out(int argc, char **argv)
{
	if (argc != 11)
		return 2;
	const std::string input = argv[2];
	const double freq = std::atof(argv[3]), amp = std::atof(argv[4]), iAbc = std::atof(argv[5]);
	const double res = std::atof(argv[6]), volume = std::atof(argv[7]);
	const double seconds = std::atof(argv[8]), from = std::atof(argv[9]);
	FILE *o = std::fopen(argv[10], "w");
	if (o == nullptr)
		return 1;
	tb303::Voice::Impl v;
	v.setRates(176400, 44100);
	useCircuit(v);
	const double kr = tb303::taperB(res);
	// The wiper as the voice's filter leaves it. An impulse has no one frequency: it takes the loads at 1 kHz
	// (suite.py runs the two branches apart and joins them at each frequency).
	const double wiper = v.cal.resWiperLoads ? wiperShare(input == "sine" ? freq : 1000, kr) : kr * 50e3 / (50e3 + kr * (1 - kr) * 50e3);
	const long n = long(seconds * v.fs), kick = long(from * v.fs);
	v.setVolume(volume);
	for (long i = 0; i < n; ++i) {
		const double t = i * v.h;
		v.vcfOut = input == "sine" ? amp * std::sin(2 * tb303::kPi * freq * t) : (i == kick ? amp : 0.0);
		v.vcfWiper = wiper * v.vcfOut;
		const double vca = v.vcaStep(iAbc);
		const double y = v.outputStage(vca);
		if (t >= from)
			std::fprintf(o, "%.9f %.6f %.9f %.9f\n", t, v.vcfOut, y, vca);
	}
	std::fclose(o);
	return 0;
}

int voice(int argc, char **argv)
{
	if (argc != 9)
		return 2;
	const auto kn = numbers(argv[3], ',');
	tb303::Controls k;
	k.cutoff = kn.at(0);
	k.resonance = kn.at(1);
	k.envMod = kn.at(2);
	k.decay = kn.at(3);
	k.accent = kn.at(4);
	k.volume = kn.at(5);
	k.square = std::string(argv[4]) == "square";
	const int note = std::atoi(argv[5]);
	struct Note {
		double on, off;
		bool accent;
	};
	std::vector<Note> notes;
	{
		const std::string all = argv[6];
		size_t a = 0;
		while (a < all.size()) {
			size_t b = all.find(';', a);
			if (b == std::string::npos)
				b = all.size();
			const auto n = numbers(all.substr(a, b - a), ',');
			notes.push_back({n.at(0), n.at(1), n.at(2) > 0.5});
			a = b + 1;
		}
	}
	const double seconds = std::atof(argv[7]);
	FILE *out = std::fopen(argv[8], "w");
	if (out == nullptr)
		return 1;
	const double fs = 44100;
	// The calibration's TM3, from a bare Impl set up the same way.
	tb303::Voice::Impl probe;
	probe.setRates(176400, fs);
	useCircuit(probe);
	tb303::Voice voice;
	voice.prepare(fs);
	voice.setCalibration(probe.cal);
	voice.setControls(k);
	tb303::CpuLines lines;
	lines.note = note;
	voice.setLines(lines, 0);
	float y = 0;
	for (int i = 0; i < int(0.3 * fs); ++i) // settle with the gate low
		voice.render(&y, 1);
	std::printf("tcut=%.6f tenv=%.6f tdec=%.6f xacc=%.6f wres=%.6f tm3=%.1f tvol=%.6f hz=%.6f latency=%.3f\n", tb303::taperA(k.cutoff),
	            tb303::taperA(k.envMod), tb303::taperA(k.decay), tb303::taperB(k.accent), tb303::taperB(k.resonance), probe.tm3,
	            tb303::taperA(k.volume), voice.probe().vcoHz, voice.latencySamples());
	unsigned triggers = 0;
	bool gateWas = false;
	for (long i = 0; i < long(seconds * fs); ++i) {
		const double t = i / fs;
		bool gate = false, accent = false;
		for (size_t n = 0; n < notes.size(); ++n) {
			gate = gate || (t >= notes[n].on && t < notes[n].off);
			const double next = n + 1 < notes.size() ? notes[n + 1].on : 1e9;
			if (t >= notes[n].on - 0.001 && t < next - 0.001)
				accent = notes[n].accent;
		}
		if (gate && !gateWas)
			++triggers;
		gateWas = gate;
		lines.gate = gate;
		lines.accent = accent;
		voice.setLines(lines, triggers);
		voice.render(&y, 1);
		std::fprintf(out, "%.6f %.6f\n", t, double(y) * tb303::kFullScaleVolts);
	}
	std::fclose(out);
	return 0;
}

// suite.py's side: each block's output as raw doubles, so nothing is lost to a text file's rounding.
int raw(int argc, char **argv)
{
	if (argc != 5)
		return 2;
	const std::string what = argv[2];
	const auto a = numbers(argv[4], ',');
	FILE *o = std::fopen(argv[3], "wb");
	if (o == nullptr)
		return 1;
	const auto put = [&](std::initializer_list<double> r) { std::fwrite(r.begin(), sizeof(double), r.size(), o); };
	const auto prepare = [](tb303::Voice::Impl &v) {
		v.setRates(176400, 44100);
		useCircuit(v);
	};
	int r = 0;
	if (what == "vco") { // Hz, seconds, from: the saw and the loaded square
		tb303::Voice::Impl v;
		prepare(v);
		v.vCv = 2.75 + std::log2(a.at(0) / 110.0);
		for (long i = 0; i < long(a.at(1) * v.fsv); ++i) {
			const double s = v.sawStep(), q = v.squareStep(s, true);
			v.c17 += v.hv / 1e-6 * (q - tb303::kVref - v.c17) / 222.2e3;
			if (i * v.hv >= a[2])
				put({s, q});
		}
	} else if (what == "vcfac") { // ladder A, RESONANCE, seconds, from, Q21 beta, tail mA: the impulse response at VCF OUT
		tb303::Voice::Impl v[2]; // with the impulse and without: the difference leaves the settling out
		for (auto &x : v) {
			prepare(x);
			x.cal.q21Beta = a.at(4);
			x.cal.q21TailmA = a.at(5);
			x.applyCalibration();
			x.vcaStep(1e-6);
			x.c17 = 8.2 - tb303::kVref;
		}
		const long n = long(a[2] * v[0].fs), k = long(a[3] * v[0].fs);
		for (long i = 0; i < n; ++i) {
			for (int j = 0; j < 2; ++j) {
				v[j].vcfStep(v[j].inputStep(8.2 + (j == 0 && i == k ? 0.5 : 0.0)), a[0], a[1]);
				v[j].vcaStep(1e-6);
			}
			if (i >= k)
				put({v[0].vcfOut - v[1].vcfOut});
		}
	} else if (what == "vcfsaw") { // Hz, ladder A, RESONANCE, seconds, from, Q21 beta, tail mA: VCF OUT with the saw
		tb303::Voice::Impl v;
		prepare(v);
		v.cal.q21Beta = a.at(5);
		v.cal.q21TailmA = a.at(6);
		v.applyCalibration();
		v.vCv = 2.75 + std::log2(a[0] / 110.0);
		v.c17 = 8.225 - tb303::kVref;
		for (long i = 0; i < long(a[3] * v.fs); ++i) {
			for (int p = 0; p < 2; ++p)
				v.vcoBuf[p] = float(v.sawStep());
			v.vcfStep(v.inputStep(v.vcoDown.process(v.vcoBuf)), a[1], a[2]);
			v.vcaStep(1e-6);
			if (i * v.h >= a[4])
				put({v.vcfOut});
		}
	} else if (what == "env") { // CUT OFF, RESONANCE, ENV MOD, DECAY, ACCENT, seconds, then on, off, accent a note
		tb303::Voice::Impl v;
		prepare(v);
		tb303::Controls k;
		k.cutoff = a.at(0);
		k.resonance = a.at(1);
		k.envMod = a.at(2);
		k.decay = a.at(3);
		k.accent = a.at(4);
		tb303::CpuLines l;
		settle(v, k);
		for (long i = 0; i < long(a.at(5) * v.fsc); ++i) {
			const double t = i / v.fsc;
			l.gate = l.accent = false;
			for (size_t n = 6; n + 2 < a.size(); n += 3) {
				l.gate = l.gate || (t >= a[n] && t < a[n + 1]);
				const double next = n + 5 < a.size() ? a[n + 3] : 1e9;
				if (t >= a[n] - 0.001 && t < next - 0.001)
					l.accent = a[n + 2] > 0.5;
			}
			v.controlStep(k, l, false);
			put({t, v.gateInt, v.meg, v.iAbcNow, v.sweepWiper, v.ifNow});
		}
	} else if (what == "out") { // 0 impulse at VCF OUT, 1 at the wiper, 2 a sine; Hz, V, the wiper's share, I_ABC, VOLUME, seconds, from
		tb303::Voice::Impl v;
		prepare(v);
		v.setVolume(a.at(5));
		const long n = long(a.at(6) * v.fs), k = long(a.at(7) * v.fs);
		for (long i = 0; i < n; ++i) {
			const double s = a[0] > 1 ? a[2] * std::sin(2 * tb303::kPi * a[1] * i * v.h) : (i == k ? a[2] : 0.0);
			v.vcfOut = a[0] == 1 ? 0 : s;
			v.vcfWiper = a[0] == 1 ? s : a[0] > 1 ? a[3] * s : 0;
			const double c = v.vcaStep(a[4]), y = v.outputStage(c);
			if (i >= k)
				put({c, y});
		}
	} else if (what == "sound") { // DAC code, host rate, seconds, TUNING: the OUTPUT jack of a held note, the filter open
		tb303::Voice::Impl bare;
		prepare(bare);
		tb303::Voice v;
		v.prepare(a.at(1));
		v.setCalibration(bare.cal);
		tb303::Controls k;
		k.cutoff = 1;
		k.resonance = 0;
		k.envMod = 0;
		k.tuning = a.at(3);
		v.setControls(k);
		tb303::CpuLines l;
		l.note = int(a[0]);
		l.gate = true;
		v.setLines(l, 1);
		float y = 0;
		for (long i = 0; i < long(a[2] * a[1]); ++i) {
			v.render(&y, 1);
			put({double(y)});
		}
	} else if (what == "slide") { // from code, to code: the CV after SLIDE, each host sample
		tb303::Voice v;
		v.prepare(44100);
		tb303::Controls k;
		v.setControls(k);
		tb303::CpuLines l;
		float y = 0;
		l.note = int(a.at(0));
		v.setLines(l, 0);
		for (int i = 0; i < 2000; ++i)
			v.render(&y, 1);
		l.note = int(a.at(1));
		l.slide = true;
		v.setLines(l, 0);
		for (int i = 0; i < 6000; ++i) {
			v.render(&y, 1);
			put({v.probe().cvVolts});
		}
	} else {
		r = 2;
	}
	std::fclose(o);
	return r;
}

} // namespace

int main(int argc, char **argv)
{
	const std::string mode = argc > 1 ? argv[1] : "";
	const int r = mode == "vco" ? vco(argc, argv) : mode == "vcf" ? vcf(argc, argv) : mode == "iff" ? iff(argc, argv) : mode == "env" ? env(argc, argv) : mode == "out" ? out(argc, argv) : mode == "voice" ? voice(argc, argv) : mode == "raw" ? raw(argc, argv) : 2;
	if (r == 2)
		std::fprintf(stderr, "usage: tb303blocks vco FREQ SECONDS FROM OUT.txt\n"
		                     "       tb303blocks vcf saw|square|sine|impulse FREQ AMP IF RES BETA TAILMA SECONDS FROM OUT.txt\n"
		                     "       tb303blocks iff CUTOFF ENVMOD RES service\n"
		                     "       tb303blocks env service CUTOFF,RES,ENVMOD,DECAY,ACCENT ON,OFF,ACC;... SECONDS OUT.txt\n"
		                     "       tb303blocks out sine|impulse FREQ AMP IABC RES VOLUME SECONDS FROM OUT.txt\n"
		                     "       tb303blocks voice service CUTOFF,RES,ENVMOD,DECAY,ACCENT,VOLUME saw|square NOTE ON,OFF,ACC;... SECONDS OUT.txt\n"
		                     "       tb303blocks raw vco|vcfac|vcfsaw|env|out|sound|slide OUT.bin A,B,...\n");
	return r;
}
