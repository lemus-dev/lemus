// The tools' way to a machine: the ROMs by file name from one folder (the private ROM folder,
// private/roms/korgm1), Korg's preload dump from there too when it is present.
#pragma once

#include "korgm1/core/machine.h"
#include "korgm1/core/preload.h"
#include "korgm1/core/romset.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace korgm1tools {

inline std::vector<uint8_t> readFile(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

struct RomSet {
	std::vector<uint8_t> os, tables, factory;   // factory: the battery RAM with Korg's dump in
	std::vector<int16_t> pcm;
	bool ok = false;

	explicit RomSet(const std::string &dir)
	{
		const auto lo = readFile(dir + "/rev19-ic32-880319.bin"), hi = readFile(dir + "/rev19-ic23-880219.bin");
		tables = readFile(dir + "/ic30.bin");
		std::vector<std::vector<uint8_t>> chips;
		const uint8_t *p[8];
		for (int c = 0; c < 8; c++)
		{
			chips.push_back(readFile(dir + "/ic" + std::to_string(36 + c) + ".bin"));
			if (chips.back().size() != 0x80000)
			{
				std::fprintf(stderr, "%s/ic%d.bin: missing or not 512 KB\n", dir.c_str(), 36 + c);
				return;
			}
		}
		for (int c = 0; c < 8; c++)
			p[c] = chips[size_t(c)].data();
		if (lo.size() != 0x10000 || hi.size() != 0x10000 || tables.size() != 0x10000)
		{
			std::fprintf(stderr, "%s: the OS (rev19-ic32/ic23) or ic30.bin missing\n", dir.c_str());
			return;
		}
		os = korgm1::joinOs(lo.data(), hi.data());
		pcm = korgm1::joinPcm(p);
		const auto syx = readFile(dir + "/M1preld.syx");
		if (!syx.empty())
			factory = korgm1::factoryRam(os, syx.data(), syx.size());
		ok = true;
	}

	// a new unit as the plugin makes one: with Korg's factory data in its battery RAM, booted
	std::unique_ptr<korgm1::Machine> newMachine(double rate) const
	{
		auto m = std::make_unique<korgm1::Machine>(os, pcm, tables);
		if (!factory.empty())
			std::copy(factory.begin(), factory.end(), m->board().ram().begin());
		m->boot();
		m->prepare(rate);
		return m;
	}
};

} // namespace korgm1tools
