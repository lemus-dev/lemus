// tr606voicerun: renders the TR-606 voice board alone (no CPU): hits at given times, as the CPU
// board would give them (the voices' data lines and the 1.15 ms trigger), to a WAV, with the
// solvers' statistics.
//
//   tr606voicerun OUT.wav --hit TIME:VOICE[+VOICE...][+ac] ... [--seconds S] [--rate HZ]
//                 [--set KNOB=VALUE]... [--part section.param=value]... [--metal F1,..,F6] [--noise VOLTS] [--tempo ROTATION]
//                 [--probe SIGNAL]... [--volts]
//
// VOICE: bd sd lt ht cy oh ch. KNOB: accent bd sd tom cy hat volume (0-1). --probe writes the named
// board signals ("trig", "jack.bd", "hi") as extra channels.
#include "tr606/core/tempo.h"
#include "tr606/core/voiceboard.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {
void writeWav(const char *path, const std::vector<std::vector<float>> &ch, int rate)
{
	const int nch = int(ch.size());
	const size_t n = ch.empty() ? 0 : ch[0].size();
	std::ofstream f(path, std::ios::binary);
	auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
	f.write("RIFF", 4);
	u32(uint32_t(36 + n * size_t(nch) * 4));
	f.write("WAVEfmt ", 8);
	u32(16);
	u16(3); // float
	u16(uint16_t(nch));
	u32(uint32_t(rate));
	u32(uint32_t(rate * nch * 4));
	u16(uint16_t(nch * 4));
	u16(32);
	f.write("data", 4);
	u32(uint32_t(n * size_t(nch) * 4));
	for (size_t i = 0; i < n; ++i)
		for (int c = 0; c < nch; ++c)
			f.write(reinterpret_cast<const char *>(&ch[size_t(c)][i]), 4);
}

uint16_t voiceBits(const std::string &spec)
{
	static const char *const names[] = {"bd", "sd", "lt", "ht", "cy", "oh", "ch", "ac"};
	uint16_t bits = 0;
	size_t pos = 0;
	while (pos <= spec.size()) {
		const size_t plus = spec.find('+', pos);
		const std::string v = spec.substr(pos, plus == std::string::npos ? std::string::npos : plus - pos);
		for (int k = 0; k < 8; ++k)
			if (v == names[k])
				bits |= uint16_t(1 << k);
		if (plus == std::string::npos)
			break;
		pos = plus + 1;
	}
	return bits;
}
} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: tr606voicerun OUT.wav --hit TIME:VOICE[+ac] ... [--seconds S] [--rate HZ] [--set KNOB=V] [--part s.p=v] [--metal F1,..,F6] [--duty D] [--noise V] [--tempo R] [--probe SIG] [--volts]\n");
		return 2;
	}
	double seconds = 1.5, rate = 48000, tempo = 0.5;
	std::vector<std::pair<double, uint16_t>> hits;
	std::vector<std::string> probes;
	bool volts = false;
	tr606::Controls controls;
	tr606::Calibration cal = tr606::unitCalibration();
	for (int i = 2; i < argc; ++i) {
		const std::string a = argv[i];
		const std::string v = i + 1 < argc ? argv[i + 1] : "";
		if (a == "--hit") {
			const auto colon = v.find(':');
			hits.push_back({std::atof(v.substr(0, colon).c_str()), voiceBits(v.substr(colon + 1))});
			++i;
		} else if (a == "--seconds") {
			seconds = std::atof(v.c_str());
			++i;
		} else if (a == "--rate") {
			rate = std::atof(v.c_str());
			++i;
		} else if (a == "--tempo") {
			tempo = std::atof(v.c_str());
			++i;
		} else if (a == "--probe") {
			probes.push_back(v);
			++i;
		} else if (a == "--set") {
			const auto eq = v.find('=');
			const std::string k = v.substr(0, eq);
			const double x = std::atof(v.substr(eq + 1).c_str());
			if (k == "accent") controls.accent = x;
			else if (k == "bd") controls.bdLevel = x;
			else if (k == "sd") controls.sdLevel = x;
			else if (k == "tom") controls.tomLevel = x;
			else if (k == "cy") controls.cyLevel = x;
			else if (k == "hat") controls.hatLevel = x;
			else if (k == "volume") controls.volume = x;
			else std::fprintf(stderr, "unknown knob %s\n", k.c_str());
			++i;
		} else if (a == "--metal") {
			// the six oscillators in Hz, o1..o6 (Calibration::metalHz), comma separated
			std::stringstream ss(v);
			std::string f;
			for (size_t k = 0; k < 6 && std::getline(ss, f, ','); ++k)
				cal.metalHz[k] = std::atof(f.c_str());
			++i;
		} else if (a == "--volts") {
			volts = true; // the OUTPUT jack's channel in volts rather than full scale
		} else if (a == "--noise") {
			// the noise trim: TP-4's rms in volts (Calibration::noiseRms)
			cal.noiseRms = std::atof(v.c_str());
			++i;
		} else if (a == "--duty") {
			// the metal oscillators' high time as a share of the period (Calibration::metalDuty)
			cal.metalDuty = std::atof(v.c_str());
			++i;
		} else if (a == "--part") {
			const auto eq = v.find('=');
			cal.parts[v.substr(0, eq)] = std::atof(v.substr(eq + 1).c_str());
			++i;
		}
	}
	tr606::VoiceBoard board;
	board.setControls(controls);
	board.setCalibration(cal); // prepares at the default rate
	board.prepare(rate);
	tr606::TempoOsc osc;
	const long n = long(seconds * rate);
	std::vector<std::vector<float>> ch(1 + probes.size(), std::vector<float>(size_t(n)));
	const long trigLen = long(0.00115 * rate);
	for (long i = 0; i < n; ++i) {
		const double t = double(i) / rate;
		uint16_t data = 0;
		bool trig = false;
		for (const auto &[at, bits] : hits) {
			const long s = long(at * rate);
			if (i >= s - long(0.0005 * rate) && i < s + trigLen + long(0.0002 * rate))
				data |= bits; // the data before, through and just after the trigger
			if (i >= s && i < s + trigLen)
				trig = true;
		}
		(void)t;
		board.setLines(trig, data);
		osc.advance(1.0 / rate, tempo);
		const uint8_t tclk = osc.pulsed() ? 1 : 0;
		board.render(&ch[0][size_t(i)], 1, &tclk);
		for (size_t p = 0; p < probes.size(); ++p)
			ch[1 + p][size_t(i)] = float(board.signal(probes[p]));
	}
	if (volts)
		for (auto &v : ch[0])
			v = float(v * tr606::VoiceBoard::kVoltsFullScale);
	writeWav(argv[1], ch, int(rate));
	std::fprintf(stderr, "%s", board.blockReport().c_str());
	for (const auto &s : board.solverStats())
		if (s.stats.failures)
			std::fprintf(stderr, "%s: %ld unconverged steps\n", s.name.c_str(), long(s.stats.failures));
	return 0;
}
