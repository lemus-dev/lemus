// Renders the Pro-One headless to a WAV file (mono float, AUDIO OUT x Voice::kOutputScale).
//   proonerender out.wav [--rate 48000] [--seconds 2] [--set name=value ...] [--key K:ON:OFF ...]
//                [--at T:name=value ...] [--wheel T:PITCH:MOD ...] [--probe FILE.csv]
// --at changes a control at T seconds; --probe writes the voice's probes once per host sample.
// K is a key (0 = C0 .. 36 = C3), ON and OFF in seconds. --set takes the controls by their
// parameter names (cutoff=6.5, osca_octave=2, seq=0, arp=1, ...); see setControl below.
#include "proone/core/machine.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

using namespace proone;

bool setControl(Controls &c, const std::string &name, double v)
{
	const bool b = v >= 0.5;
	const int i = int(v + 0.5);
	struct D {
		const char *n;
		double *d;
	};
	const D knobs[] = {{"osca_freq", &c.oscAFreq}, {"osca_pw", &c.oscAPw}, {"oscb_freq", &c.oscBFreq}, {"oscb_pw", &c.oscBPw},
	                   {"glide", &c.glide}, {"mix_a", &c.mixA}, {"mix_b", &c.mixB}, {"mix_noise", &c.mixNoise}, {"cutoff", &c.cutoff},
	                   {"resonance", &c.resonance}, {"filt_env", &c.filtEnvAmt}, {"filt_kbd", &c.filtKbdAmt}, {"filt_a", &c.filtA},
	                   {"filt_d", &c.filtD}, {"filt_s", &c.filtS}, {"filt_r", &c.filtR}, {"amp_a", &c.ampA}, {"amp_d", &c.ampD},
	                   {"amp_s", &c.ampS}, {"amp_r", &c.ampR}, {"lfo_freq", &c.lfoFreq}, {"mod_fenv", &c.modFiltEnvAmt},
	                   {"mod_oscb", &c.modOscBAmt}, {"mod_lfo", &c.modLfoAmt}, {"volume", &c.volume}, {"tune", &c.masterTune}};
	for (const auto &k : knobs)
		if (name == k.n) {
			*k.d = v;
			return true;
		}
	struct B {
		const char *n;
		bool *b;
	};
	const B toggles[] = {{"osca_saw", &c.oscASaw}, {"osca_pulse", &c.oscAPulse}, {"osca_sync", &c.oscASync}, {"oscb_saw", &c.oscBSaw},
	                     {"oscb_tri", &c.oscBTri}, {"oscb_pulse", &c.oscBPulse}, {"oscb_lofreq", &c.oscBLoFreq}, {"oscb_kybd", &c.oscBKybd},
	                     {"glide_auto", &c.glideAuto}, {"lfo_saw", &c.lfoSaw}, {"lfo_tri", &c.lfoTri}, {"lfo_square", &c.lfoSquare},
	                     {"retrig", &c.retrig}, {"repeat", &c.repeat}, {"drone", &c.drone}, {"record", &c.record}};
	for (const auto &t : toggles)
		if (name == t.n) {
			*t.b = b;
			return true;
		}
	if (name == "osca_octave")
		c.oscAOctave = i;
	else if (name == "oscb_octave")
		c.oscBOctave = i;
	else if (name == "route_fenv")
		c.routeFiltEnv = Route(i);
	else if (name == "route_oscb")
		c.routeOscB = Route(i);
	else if (name == "route_lfo")
		c.routeLfo = Route(i);
	else if (name == "dest_osca_freq")
		c.destOscAFreq = Dest(i);
	else if (name == "dest_osca_pw")
		c.destOscAPw = Dest(i);
	else if (name == "dest_oscb_freq")
		c.destOscBFreq = Dest(i);
	else if (name == "dest_oscb_pw")
		c.destOscBPw = Dest(i);
	else if (name == "dest_filter")
		c.destFilter = Dest(i);
	else if (name == "seq")
		c.seq = SeqBank(i);
	else if (name == "arp")
		c.arp = Arp(i);
	else
		return false;
	return true;
}

void writeWav(const char *path, const std::vector<float> &x, int rate)
{
	FILE *f = std::fopen(path, "wb");
	if (f == nullptr) {
		std::fprintf(stderr, "can't write %s\n", path);
		std::exit(1);
	}
	auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
	auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
	const uint32_t bytes = uint32_t(x.size() * 4);
	std::fwrite("RIFF", 1, 4, f);
	u32(36 + bytes);
	std::fwrite("WAVEfmt ", 1, 8, f);
	u32(16);
	u16(3);
	u16(1);
	u32(uint32_t(rate));
	u32(uint32_t(rate * 4));
	u16(4);
	u16(32);
	std::fwrite("data", 1, 4, f);
	u32(bytes);
	std::fwrite(x.data(), 4, x.size(), f);
	std::fclose(f);
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: proonerender out.wav [--rate R] [--seconds S] [--set name=value] [--key K:ON:OFF]\n");
		return 1;
	}
	int rate = 48000;
	double seconds = 2;
	Controls c;
	struct Key {
		int k;
		double on, off;
	};
	std::vector<Key> keys;
	struct At {
		double t;
		std::string name;
		double v;
	};
	std::vector<At> ats;
	struct WheelAt {
		double t, pitch, mod;
	};
	std::vector<WheelAt> wheels;
	const char *probePath = nullptr;
	for (int a = 2; a < argc; ++a) {
		const std::string arg = argv[a];
		if (arg == "--rate" && a + 1 < argc)
			rate = std::atoi(argv[++a]);
		else if (arg == "--seconds" && a + 1 < argc)
			seconds = std::atof(argv[++a]);
		else if (arg == "--set" && a + 1 < argc) {
			const std::string s = argv[++a];
			const auto eq = s.find('=');
			if (eq == std::string::npos || !setControl(c, s.substr(0, eq), std::atof(s.c_str() + eq + 1))) {
				std::fprintf(stderr, "unknown control: %s\n", s.c_str());
				return 1;
			}
		} else if (arg == "--at" && a + 1 < argc) {
			const std::string s = argv[++a];
			const auto colon = s.find(':'), eq = s.find('=');
			if (colon == std::string::npos || eq == std::string::npos) {
				std::fprintf(stderr, "--at T:name=value\n");
				return 1;
			}
			ats.push_back({std::atof(s.c_str()), s.substr(colon + 1, eq - colon - 1), std::atof(s.c_str() + eq + 1)});
		} else if (arg == "--wheel" && a + 1 < argc) {
			WheelAt w{};
			if (std::sscanf(argv[++a], "%lf:%lf:%lf", &w.t, &w.pitch, &w.mod) != 3) {
				std::fprintf(stderr, "--wheel T:PITCH:MOD\n");
				return 1;
			}
			wheels.push_back(w);
		} else if (arg == "--probe" && a + 1 < argc) {
			probePath = argv[++a];
		} else if (arg == "--key" && a + 1 < argc) {
			Key k{};
			if (std::sscanf(argv[++a], "%d:%lf:%lf", &k.k, &k.on, &k.off) != 3) {
				std::fprintf(stderr, "--key K:ON:OFF\n");
				return 1;
			}
			keys.push_back(k);
		} else {
			std::fprintf(stderr, "unknown argument: %s\n", arg.c_str());
			return 1;
		}
	}
	Machine m;
	m.setControls(c);
	m.prepare(rate);
	m.powerOn();
	const int total = int(seconds * rate);
	std::vector<float> out(size_t(total), 0.0f);
	FILE *probe = probePath != nullptr ? std::fopen(probePath, "w") : nullptr;
	if (probe != nullptr)
		std::fprintf(probe, "t,cv,oscAHz,oscBHz,cutoffHz,filtEnv,ampEnv,lfo,pwA,pwB,lfoHz,glide,v12,iCr,vcaIn,gate\n");
	const int block = probe != nullptr ? 1 : 64;
	for (int pos = 0; pos < total; pos += block) {
		const double t0 = double(pos) / rate, t1 = double(pos + block) / rate;
		for (const auto &k : keys) {
			if (k.on >= t0 && k.on < t1)
				m.setKey(k.k, true);
			if (k.off >= t0 && k.off < t1)
				m.setKey(k.k, false);
		}
		bool changed = false;
		for (const auto &x : ats)
			if (x.t >= t0 && x.t < t1)
				changed = setControl(c, x.name, x.v) || changed;
		if (changed)
			m.setControls(c);
		for (const auto &w : wheels)
			if (w.t >= t0 && w.t < t1)
				m.setWheels({w.pitch, w.mod});
		m.render(out.data() + pos, std::min(block, total - pos), nullptr);
		if (probe != nullptr) {
			const auto p = m.voice().probe();
			std::fprintf(probe, "%.6f,%.6f,%.4f,%.4f,%.2f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.6f,%.6f,%.4g,%.5f,%d\n", t0, p.cv, p.oscAHz, p.oscBHz,
			             p.cutoffHz, p.filtEnv, p.ampEnv, p.lfo, p.pwA, p.pwB, p.lfoHz, p.glide, p.v12, p.iCr, p.vcaIn, int(m.board().gate()));
		}
	}
	if (probe != nullptr)
		std::fclose(probe);
	writeWav(argv[1], out, rate);
	return 0;
}
