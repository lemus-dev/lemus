#pragma once

// SERVICE's settings (plugin/HardwareService.cpp): the four trimmers of the service notes'
// ADJUSTMENT (S1 p.8). The processor applies them (TR606Processor::setService), the view draws and
// turns them; the defaults are the factory's trims.

#include "tr606/core/machine.h"
#include "tr606/core/tempo.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace tr606::service {

// ------------------------------------------------------------------ the trimmers
enum Trim : int { TM1, TM2, TM3, T1, kTrims };

struct TrimDef {
	const char *ref, *name, *where, *procedure;
};
inline constexpr TrimDef kTrimDefs[kTrims] = {
	{"TM1", "INT CLOCK", "main", "TP2: 1.8 ms a cycle"},
	{"TM2", "TEMPO CLOCK", "main", "TP3, TEMPO at FAST: 8 ms a cycle"},
	{"TM3", "NOISE GENERATOR", "main", "TP: 130 mV rms"},
	{"T1", "CPU CLOCK", "main", "TP1: 2.2 us a cycle"},
};

// TM1 (100k B) with R9 || R10 (75k) charges C7 of the INT clock (IC1, S1 p.4 B-14); C7 empties
// through D5 and R11 (10k). The period follows R + (R || 10k), R = 75k + TM1. Where on its track
// the factory's 1.8 ms falls depends on IC1's thresholds (the HD14584's spread): taken as the middle.
inline double intClockSeconds(double rotation)
{
	auto g = [](double r) { return r + r * 10e3 / (r + 10e3); };
	return Machine::kIrqSeconds * g(75e3 + 100e3 * std::clamp(rotation, 0.0, 1.0)) / g(75e3 + 100e3 * 0.5);
}
inline constexpr double kTm1Factory = 0.5;

// TM2 (220k B from S/N 148400, S1 p.8) with R12 (47k): the tempo oscillator's fixed resistance
// (core/tempo.h). The factory trims it for 8 ms at FAST: R12 + TM2 = TempoOsc::kFixedOhms.
inline constexpr double kTm2Ohms = 220e3;
inline double tempoFixedOhms(double rotation) { return 47e3 + kTm2Ohms * std::clamp(rotation, 0.0, 1.0); }
inline double tm2Factory() { return (TempoOsc::kFixedOhms - 47e3) / kTm2Ohms; }
inline double tp3FastSeconds(double fixedOhms) { return TempoOsc::kFastPeriod * fixedOhms / TempoOsc::kFixedOhms; }

// TM3 (10k B, a rheostat in IC10b's gain leg, core/netlists/noise.cir): the voice board turns it.
inline constexpr double kTm3Factory = 0.5;

// T1: the CPU clock's coil (an IFT, TI S74230): its slug trims the LC oscillator to 454.5 kHz
// (2.2 us at TP1). Its reach isn't given: taken as 10 % either way.
inline constexpr double kCpuHz = 454545.0;
inline double cpuHz(double rotation) { return kCpuHz * (0.9 + 0.2 * std::clamp(rotation, 0.0, 1.0)); }
inline constexpr double kT1Factory = 0.5;

inline double trimFactory(int i)
{
	return i == TM1 ? kTm1Factory : i == TM2 ? tm2Factory() : i == TM3 ? kTm3Factory : kT1Factory;
}

struct Settings {
	std::array<double, kTrims> trims{kTm1Factory, tm2Factory(), kTm3Factory, kT1Factory};

	bool trimOff(int i) const { return std::abs(trims[size_t(i)] - trimFactory(i)) > 1e-6; }
	bool offDefault() const // SERVICE's dot
	{
		for (int i = 0; i < kTrims; ++i)
			if (trimOff(i))
				return true;
		return false;
	}
};

} // namespace tr606::service
