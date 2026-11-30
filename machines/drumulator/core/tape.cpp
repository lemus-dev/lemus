#include "tape.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace drumulator::tape {

namespace {

uint32_t le(const std::vector<uint8_t> &b, size_t o, int n)
{
	uint32_t v = 0;
	for (int i = n - 1; i >= 0; --i)
		v = v << 8 | b[o + size_t(i)];
	return v;
}

// The channels of a 16-bit PCM WAV, -1..1, and its rate; false if it isn't one.
bool readWav(const std::vector<uint8_t> &b, std::vector<std::vector<float>> &ch, double &rate)
{
	if (b.size() < 12 || std::memcmp(b.data(), "RIFF", 4) != 0 || std::memcmp(b.data() + 8, "WAVE", 4) != 0)
		return false;
	int chans = 0, bits = 0, format = 0;
	for (size_t o = 12; o + 8 <= b.size();) {
		const size_t len = le(b, o + 4, 4);
		if (std::memcmp(b.data() + o, "fmt ", 4) == 0 && len >= 16 && o + 24 <= b.size()) {
			format = int(le(b, o + 8, 2));
			chans = int(le(b, o + 10, 2));
			rate = double(le(b, o + 12, 4));
			bits = int(le(b, o + 22, 2));
		} else if (std::memcmp(b.data() + o, "data", 4) == 0) {
			if (format != 1 || bits != 16 || chans < 1 || chans > 2 || rate < 8000)
				return false;
			const size_t frames = std::min(len, b.size() - o - 8) / size_t(2 * chans);
			ch.assign(size_t(chans), std::vector<float>(frames));
			for (size_t i = 0; i < frames; ++i)
				for (int c = 0; c < chans; ++c)
					ch[size_t(c)][i] = float(int16_t(le(b, o + 8 + (i * size_t(chans) + size_t(c)) * 2, 2))) / 32768.0f;
			return frames > 0;
		}
		o += 8 + len + (len & 1);
	}
	return false;
}

// The level of the loud part: the 90th percentile of 50 ms blocks' RMS.
double level(const std::vector<float> &x, double rate)
{
	const size_t block = size_t(rate * 0.05);
	std::vector<double> rms;
	for (size_t i = 0; i + block <= x.size(); i += block) {
		double s = 0;
		for (size_t j = i; j < i + block; ++j)
			s += double(x[j]) * x[j];
		rms.push_back(std::sqrt(s / double(block)));
	}
	if (rms.empty())
		return 0;
	std::sort(rms.begin(), rms.end());
	return rms[rms.size() * 9 / 10];
}

// How many samples b lags a (within +-32), from the loudest second.
int lag(const std::vector<float> &a, const std::vector<float> &b, double rate)
{
	const size_t len = size_t(rate), n = std::min(a.size(), b.size());
	if (n < len + 64)
		return 0;
	size_t at = 32;
	double loud = -1;
	for (size_t i = 32; i + len + 32 <= n; i += len / 2) {
		double s = 0;
		for (size_t j = i; j < i + len; j += 8)
			s += double(a[j]) * a[j];
		if (s > loud)
			loud = s, at = i;
	}
	int best = 0;
	double bestC = -1e30;
	for (int d = -32; d <= 32; ++d) {
		double c = 0;
		for (size_t j = at; j < at + len; ++j)
			c += double(a[j]) * b[size_t(std::ptrdiff_t(j) + d)];
		if (c > bestC)
			bestC = c, best = d;
	}
	return best;
}

} // namespace

std::vector<bool> halves(const std::vector<uint8_t> &wav)
{
	std::vector<std::vector<float>> ch;
	double rate = 0;
	if (!readWav(wav, ch, rate))
		return {};
	std::vector<float> x = ch[0];
	if (ch.size() == 2) {
		// two heads of one tape, one a little behind the other: averaged, each one's dropouts
		// fill in from the other
		const int d = lag(ch[0], ch[1], rate);
		for (size_t i = 0; i < x.size(); ++i) {
			const std::ptrdiff_t j = std::ptrdiff_t(i) + d;
			x[i] = j >= 0 && j < std::ptrdiff_t(ch[1].size()) ? 0.5f * (ch[0][i] + ch[1][size_t(j)]) : ch[0][i];
		}
	}
	const double hyst = 0.18 * level(x, rate);
	if (hyst <= 0)
		return {};

	// the comparator, then each half's length
	std::vector<double> len;
	bool high = false;
	size_t last = 0;
	for (size_t i = 0; i < x.size(); ++i)
		if (high ? x[i] < -hyst : x[i] > hyst) {
			high = !high;
			if (last > 0)
				len.push_back(double(i - last) / rate * 1e6);
			last = i;
		}

	// the longest stretch in the format
	std::vector<bool> best, run;
	auto close = [&] {
		if (run.size() > best.size())
			best = run;
		run.clear();
	};
	for (size_t i = 0; i < len.size(); ++i) {
		if (len[i] > 600) {
			close();
		} else if (len[i] >= 300) {
			run.push_back(true);
		} else if (i + 1 < len.size() && len[i + 1] < 300) {
			run.push_back(false);
			run.push_back(false);
			++i;
		} else {
			close();
		}
	}
	close();
	if (best.size() < 2000)
		return {};
	return best;
}

} // namespace drumulator::tape
