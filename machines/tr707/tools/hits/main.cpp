// tr707hits: every TR-707 sound as a one-shot, through the voicing board alone (no program ROM:
// the trigger, accent and voice select latches set as the firmware sets them for a MIDI note).
//
//   tr707hits [--roms DIR] [--out DIR] [--rate HZ] [--accent CODE] [--mix] [--level POS] [--volume POS]
//
// Writes <out>/<sound>.wav (float, volts): the sound's individual out (mono), or with --mix the
// MIX OUT L and R (stereo). CODE is the ACCENT CV latch, 0-63 (the firmware's 7F velocity gives 63).
#include "machine.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace tr707;

namespace {

std::vector<uint8_t> readFile(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

void writeWav(const std::string &path, const std::vector<float> &x, int rate, int channels = 1)
{
	std::ofstream f(path, std::ios::binary);
	const auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
	const auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
	const uint32_t bytes = uint32_t(x.size() * 4);
	f.write("RIFF", 4);
	u32(36 + bytes);
	f.write("WAVEfmt ", 8);
	u32(16);
	u16(3);
	u16(uint16_t(channels));
	u32(uint32_t(rate));
	u32(uint32_t(rate * 4 * channels));
	u16(uint16_t(4 * channels));
	u16(32);
	f.write("data", 4);
	u32(bytes);
	f.write(reinterpret_cast<const char *>(x.data()), std::streamsize(bytes));
}

struct Sound {
	const char *name;
	int note;
	int channel;
};
const Sound kSounds[] = {
	{"bd1", 35, kChBass}, {"bd2", 36, kChBass}, {"sd1", 38, kChSnare}, {"sd2", 40, kChSnare},
	{"lt", 41, kChLowTom}, {"mt", 45, kChMidTom}, {"ht", 48, kChHiTom}, {"rim", 37, kChRim},
	{"cow", 56, kChRim}, {"hcp", 39, kChClap}, {"tamb", 54, kChClap}, {"chh", 42, kChHiHat},
	{"ohh", 46, kChHiHat}, {"crash", 49, kChCrash}, {"ride", 51, kChRide},
};

} // namespace

int main(int argc, char **argv)
{
	std::string roms = std::string(LEMUS_TR707_PRIVATE_ROMS) + "/tr707", out = ".";
	int rate = 48000, accent = 63;
	bool mix = false;
	double level = 0.75, volume = 0.75, seconds = 3.0; // the panel's defaults
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		const auto next = [&] { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
		if (a == "--roms") roms = next();
		else if (a == "--out") out = next();
		else if (a == "--rate") rate = std::atoi(next().c_str());
		else if (a == "--accent") accent = std::atoi(next().c_str());
		else if (a == "--mix") mix = true;
		else if (a == "--level") level = std::atof(next().c_str());
		else if (a == "--volume") volume = std::atof(next().c_str());
		else if (a == "--seconds") seconds = std::atof(next().c_str());
		else {
			std::fprintf(stderr, "unknown argument %s\n", a.c_str());
			return 1;
		}
	}
	auto v = readFile(roms + "/hn61256p_c71_15179694.ic34");
	const auto v2 = readFile(roms + "/hn61256p_c72_15179695.ic35");
	v.insert(v.end(), v2.begin(), v2.end());
	const auto crash = readFile(roms + "/hn61256p_c73_15179696.ic19");
	const auto ride = readFile(roms + "/hn61256p_c74_15179697.ic22");
	if (v.size() != kVoiceRomSize || crash.size() != kCymbalRomSize || ride.size() != kCymbalRomSize) {
		std::fprintf(stderr, "sound ROMs missing in %s\n", roms.c_str());
		return 1;
	}
	for (const Sound &s : kSounds) {
		Machine m({}, v, crash, ride);
		m.prepare(rate);
		for (int c = 0; c < kChannelCount; ++c)
			m.voices().setLevel(c, level);
		m.voices().setVolume(volume);
		// settle (the coupling capacitors from power-on) before the hit
		std::vector<float> l(static_cast<size_t>(rate)), r(static_cast<size_t>(rate)), ch(static_cast<size_t>(rate));
		float *outs[kOutputs]{};
		outs[0] = l.data();
		outs[1] = r.data();
		outs[2 + s.channel] = ch.data();
		for (int k = 0; k < 4; ++k)
			m.render(outs, rate);
		// a note with the velocity that gives the accent code
		const uint8_t vel = uint8_t(std::min(127, accent * 2 + 1));
		m.midiIn(0x99);
		m.midiIn(uint8_t(s.note));
		m.midiIn(vel);
		const int n = int(seconds * rate);
		l.resize(size_t(n));
		r.resize(size_t(n));
		ch.resize(size_t(n));
		outs[0] = l.data();
		outs[1] = r.data();
		outs[2 + s.channel] = ch.data();
		m.render(outs, n);
		std::vector<float> y(static_cast<size_t>(n) * (mix ? 2 : 1));
		for (int i = 0; i < n; ++i) {
			if (mix) {
				y[2 * size_t(i)] = l[size_t(i)] * float(Machine::kVoltsFullScale);
				y[2 * size_t(i) + 1] = r[size_t(i)] * float(Machine::kVoltsFullScale);
			} else {
				y[size_t(i)] = ch[size_t(i)] * float(Machine::kVoltsFullScale);
			}
		}
		writeWav(out + "/" + s.name + ".wav", y, rate, mix ? 2 : 1);
	}
	return 0;
}
