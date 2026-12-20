// r100circuitrun: the analog model's sections as JSON for tools/spice/suite.py. Each section's
// netlist (as core/analog.cpp builds it), its continuous state space, and frame()-driven
// responses: a code step into IND 1, L and R; a metronome burst (its gate edges, the METRONOME
// jack and L). Also the metronome's oscillator half periods.
//
//   r100circuitrun > out.json
#include "analog.h"
#include "metronome.h"

#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>

using namespace r100;

namespace {

constexpr double kFrame = 1.0 / kFrameRate;
constexpr double kStep = kFrame / kAnalogOversample;
constexpr double kSlot = 3.2e-6;
constexpr int kFrames = 400; // 12.8 ms

struct Mix {
	const char *name;
	double volume, metro;
	bool plugged;
};
constexpr Mix kMixes[] = {
	{"mix_v100_m50", 1.0, 0.5, false},
	{"mix_v50_m0", 0.5, 0.0, false},
	{"mix_v25_m100_plugged", 0.25, 1.0, true},
};

void matrix(const char *key, int rows, int cols, const double (*m)[16], bool last = false)
{
	std::printf("\"%s\": [", key);
	for (int i = 0; i < rows; ++i) {
		std::printf("%s[", i ? ", " : "");
		for (int j = 0; j < cols; ++j)
			std::printf("%s%.17g", j ? ", " : "", m[i][j]);
		std::printf("]");
	}
	std::printf("]%s", last ? "" : ", ");
}

void matrix4(const char *key, int rows, int cols, const double (*m)[4], bool last = false)
{
	std::printf("\"%s\": [", key);
	for (int i = 0; i < rows; ++i) {
		std::printf("%s[", i ? ", " : "");
		for (int j = 0; j < cols; ++j)
			std::printf("%s%.17g", j ? ", " : "", m[i][j]);
		std::printf("]");
	}
	std::printf("]%s", last ? "" : ", ");
}

void section(const char *name, const Analog::Netlist &nl, const Mix *mix)
{
	const Analog::Section s = Analog::build(nl);
	std::printf("\"%s\": {", name);
	if (mix)
		std::printf("\"volume\": %g, \"metro\": %g, \"plugged\": %s, ", mix->volume, mix->metro, mix->plugged ? "true" : "false");
	std::printf("\"nodes\": [");
	for (int i = 0; i < nl.nodes; ++i)
		std::printf("%s\"%s\"", i ? ", " : "", nl.node[i]);
	std::printf("], \"parts\": [");
	static const char *kinds[] = {"R", "C", "V", "OPAMP"};
	for (int k = 0; k < nl.parts; ++k) {
		const auto &p = nl.part[k];
		std::printf("%s{\"kind\": \"%s\", \"name\": \"%s\", \"a\": %d, \"b\": %d, \"c\": %d, \"value\": %.17g}", k ? ", " : "",
					kinds[p.kind], p.name, p.a, p.b, p.c, p.value);
	}
	std::printf("], \"outputs\": [");
	for (int o = 0; o < nl.outputs; ++o)
		std::printf("%s{\"name\": \"%s\", \"node\": %d}", o ? ", " : "", nl.outputName[o], nl.output[o]);
	std::printf("], \"ok\": %s, \"n\": %d, \"m\": %d, \"p\": %d, ", s.ok ? "true" : "false", s.n, s.m, s.p);
	matrix("A", s.n, s.n, s.a);
	matrix4("B", s.n, s.m, s.b);
	matrix("C", s.p, s.n, s.c);
	matrix4("D", s.p, s.m, s.d, true);
	std::printf("}");
}

void samples(const char *key, const std::vector<float> &v, bool last = false)
{
	std::printf("\"%s\": [", key);
	for (size_t i = 0; i < v.size(); ++i)
		std::printf("%s%.9g", i ? ", " : "", v[i]);
	std::printf("]%s", last ? "" : ", ");
}

// One output's code step at frame 1 (the slot's instant in it); every jack and METRONOME over kFrames.
void step(const char *name, const Mix &mix, int slot, int32_t code, bool first, bool rightPlugged = true)
{
	Analog a;
	a.setRightPlugged(rightPlugged);
	a.setVolume(mix.volume);
	a.setMetronomeVolume(mix.metro);
	a.setMetronomePlugged(mix.plugged);
	std::vector<float> jl, jr, ind, met;
	float out[kAnalogOversample][Analog::kMix + Analog::kIndividual], metro[kAnalogOversample];
	for (int f = 0; f < kFrames; ++f) {
		int32_t codes[Pcm::kOutputs] = {};
		if (f >= 1)
			codes[slot] = code;
		a.frame(codes, out, true, 0, metro);
		for (int s = 0; s < kAnalogOversample; ++s) {
			jl.push_back(out[s][0]);
			jr.push_back(out[s][1]);
			ind.push_back(out[s][2]);
			met.push_back(metro[s]);
		}
	}
	const double volts = Analog::ivConverter(-double(code) * Analog::kDacVolts / Pcm::kFullScale);
	std::printf("%s{\"name\": \"%s\", \"mix\": \"%s\", \"slot\": %d, \"t0\": %.12g, \"volts\": %.17g, \"dt\": %.12g, \"right\": %s, ",
				first ? "" : ", ", name, mix.name, slot, kFrame + slot * kSlot, volts, kStep, rightPlugged ? "true" : "false");
	samples("L", jl);
	samples("R", jr);
	samples("IND1", ind);
	samples("METRO", met, true);
	std::printf("}");
}

void burst(const Mix &mix, uint8_t lines, bool first)
{
	Analog a;
	a.setVolume(mix.volume);
	a.setMetronomeVolume(mix.metro);
	a.setMetronomePlugged(mix.plugged);
	Metronome m; // the same logic, for its edge times
	std::vector<float> jl, jr, jm;
	std::vector<Metronome::Edge> edges;
	float out[kAnalogOversample][Analog::kMix + Analog::kIndividual], metro[kAnalogOversample];
	const int32_t silent[Pcm::kOutputs] = {};
	for (int f = 0; f < kFrames; ++f) {
		const uint8_t met = f >= 1 && f < 4 ? lines : 0; // the latch holds the bits ~3 ticks: a few frames here
		a.frame(silent, out, false, met, metro);
		Metronome::Edge e[Metronome::kMaxEdges];
		const int n = m.run(met, kFrame, e);
		for (int k = 0; k < n; ++k) {
			e[k].t += f * kFrame;
			edges.push_back(e[k]);
		}
		for (int s = 0; s < kAnalogOversample; ++s) {
			jl.push_back(out[s][0]);
			jr.push_back(out[s][1]);
			jm.push_back(metro[s]);
		}
	}
	std::printf("%s{\"mix\": \"%s\", \"lines\": %d, \"dt\": %.12g, \"edges\": [", first ? "" : ", ", mix.name, lines, kStep);
	for (size_t k = 0; k < edges.size(); ++k)
		std::printf("%s[%.15g, %d, %g]", k ? ", " : "", edges[k].t, edges[k].line, edges[k].level);
	std::printf("], ");
	samples("L", jl);
	samples("R", jr);
	samples("METRO", jm, true);
	std::printf("}");
}

} // namespace

int main()
{
	std::printf("{\"rate\": %.17g, \"frame\": %.17g, \"slot\": %.17g, \"antialias\": %.17g, \"coupling\": %.17g, \"rail\": %g,\n",
				Analog::kRate, kFrame, kSlot, Analog::kAntiAlias, Analog::outputCoupling(), Analog::kRail);
	std::printf("\"sections\": {");
	section("individual", Analog::individualNetlist(), nullptr);
	for (const auto &mix : kMixes) {
		std::printf(",\n");
		section(mix.name, Analog::mixNetlist(mix.volume, mix.metro, mix.plugged), &mix);
	}
	std::printf("},\n\"steps\": [");
	step("IND1", kMixes[0], Pcm::kInd1, -400, true);
	step("L", kMixes[0], Pcm::kL, -100, false);
	step("R", kMixes[1], Pcm::kR, 300, false);
	step("L plugged", kMixes[2], Pcm::kL, -200, false);
	step("L mono", kMixes[0], Pcm::kL, -100, false, false);
	std::printf("],\n\"tp100\": [");
	// TP100 (U45's output side of R46) for DAC codes as the ROM's samples: centred volts + 7.8
	const int32_t tp[] = {2047, 1024, 0, -1, -1024, -1184, -1185, -1500, -2048};
	for (size_t k = 0; k < sizeof tp / sizeof tp[0]; ++k)
		std::printf("%s[%d, %.9g]", k ? ", " : "", tp[k],
					Analog::ivConverter(-double(tp[k]) * Analog::kDacVolts / Pcm::kFullScale) + Analog::kDacVolts);
	std::printf("],\n\"bursts\": [");
	burst(kMixes[0], 3, true);
	burst(kMixes[1], 2, false);
	burst(kMixes[2], 1, false);
	std::printf("],\n\"metronome\": {\"first\": [%.12g, %.12g], \"steady\": [%.12g, %.12g], \"pulse\": %.12g, "
				"\"r30\": [%g, %g], \"r29\": [%g, %g], \"c\": [%g, %g], \"vcc\": %g, \"threshold\": %g, \"diode\": %g}}\n",
				Metronome::firstHalfPeriod(0), Metronome::firstHalfPeriod(1), Metronome::steadyHalfPeriod(0),
				Metronome::steadyHalfPeriod(1), Metronome::kPulse, Metronome::kR30[0], Metronome::kR30[1], Metronome::kR29[0],
				Metronome::kR29[1], Metronome::kC10[0], Metronome::kC10[1], Metronome::kVcc, Metronome::kThreshold,
				Metronome::kDiode);
	return 0;
}
