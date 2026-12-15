// The T4A optical cell: an electroluminescent panel that the 6AQ5A drives through C11, shining on
// cadmium-sulphide photocells (docs/research.md, "T4A"). The netlist carries the panel as a
// capacitor and hands this model its voltage each sample; this model returns the photocell's
// conductance, which the netlist's photocell element (Wcell) takes as its input the next sample.
//
// Light: an EL phosphor's brightness rises with the voltage across it as exp(-b / sqrt(|v|))
// (the Alfrey-Taylor law; Sylvania's 1961 EL handbook, research.md), and follows each half cycle
// within microseconds. The light here is that brightness through a first-order lag of tauPhosphor
// (the fit takes it to nothing, 6 us), normalised to 1 at a high voltage.
//
// The panel's charge: the phosphor conducts through insulating layers, so the charge it moves builds
// a voltage against the drive, and what one half cycle moves the next brings back. The light (the
// conduction) is the law above of the voltage less that charge, q, which moves at elCharge times the
// light. Its use here: the 6AQ5A drives the panel half a dB harder one way than the other, which a
// voltage-only law turns into 40 % more light in one half cycle, a ripple at the signal's own
// frequency and a 2nd harmonic (-43 dBc at 63 Hz against the reissues' -47 to -71: Moore, research.md);
// the charge evens the half cycles out within milliseconds (-54 dBc). Fast enough to choke each half
// cycle too, it would also make the panel's low-frequency fall (below) depend on the level; the fit
// keeps it slow (accuracy round 9: 1.4e7 V/s).
//
// An EL panel also gives less light at low frequencies for the same voltage (each half cycle lights
// it once: Sylvania's brightness is about in proportion to frequency at the bottom). The real unit
// shows it: bass-heavy passages are reduced several dB less than a voltage-only light law gives, while
// the reduction is flat within a dB from 250 Hz to 4 kHz. Here the voltage the light law sees is
// shelved below elCornerHz, down to (1 - elLowDepth) of the panel's at the lowest frequencies; both
// are fitted (accuracy round 9: 144 Hz, 0.53, so a 50 Hz tone lights the panel as one about 5 dB
// quieter at 1 kHz would).
//
// The brightening goes on above that, more slowly, until the phosphor saturates; the real unit shows
// it at its hits: a hit or passage mostly above 3 kHz is reduced about a dB more than the rest of
// the spectrum gives. Here the voltage the light law sees rises over elHfCornerHz to (1 + elHfGain) of
// the panel's, also fitted (accuracy round 9: 3.0 kHz, +2.1 dB, about twice the light).
//
// Photocell: CdS conducts by free carriers that light frees and that recombine; traps hold carriers
// and give them back slowly. That is what makes the T4's release two-stage, fast to about half and
// then slow over seconds, and longer after long or heavy reduction (the traps filled further): the
// manual's "approximately 0.06 seconds for 50% release, 0.5 to 5 seconds for complete release
// depending upon amount of previous reduction" (page 2). With n the free carriers and m the traps'
// fill (0-1):
//
//     dn/dt = kGen L - n / tauFree - kBi n^2 - kTrap n (1 - m) + m / tauTrap
//     dm/dt = kTrap n (1 - m) - m / tauTrap
//
// and the conductance is gDark + gLit n^gamma. The n^2 term is bimolecular recombination (free
// electrons meeting holes): it makes a brightly lit cell fast and a dim one slow, as CdS is (Clairex
// type 5: rise 10 ms at 100 fc, 140 ms at 1 fc; research.md).
//
// The constants are fitted to a real unit (tools/fit/la2afit, SignalTrain's, a Universal Audio
// reissue), none is published for the T4A; b and gamma are held to their published ranges (Sylvania's
// 50-63 sqrt(V), Clairex's 0.55-0.9), and the fit sits at b's top. The defaults are accuracy round
// 9's (docs/improvements.md), fitted with PEAK REDUCTION's measured taper (the netlist): the
// recordings' input level free (0 dBFS = +3.7 dBu, not the +18 dBu rounds 1-4 took), which puts the
// cell to work well below the 6AQ5A's full swing, as a hit needs: the panel then flashes far brighter
// than the level it settles at, and the cell takes the gain down about 10 dB within 10 ms (the real
// unit within 4-6 ms: improvements.md); and the gain's movement from hit to hit in the error as well
// as its envelope, with the release to half at the ends of UA's 40-80 ms (39 ms after heavy
// reduction, 81 ms after lighter). Since
// round 8 the bimolecular term is 40 times round 7's: a heavily lit cell lets go faster.
#pragma once

#include <algorithm>
#include <cmath>

namespace la2a {

constexpr double kPi = 3.14159265358979323846; // MSVC has no M_PI

struct T4Params {
	double bEl = 63; // the Alfrey-Taylor b (sqrt volts)
	double tauPhosphor = 5.62751e-06; // the phosphor's lag (s)
	double kGen = 74319.4; // carriers freed per second at full light
	double tauFree = 0.0236424; // free carriers' recombination (s)
	double kBi = 47.8588; // bimolecular recombination (per second, per unit of n)
	double kTrap = 15.3765; // capture by empty traps (per second, a carrier)
	double tauTrap = 0.228077; // traps' release (s)
	double gDark = 0.05;            // dark conductance (uS)
	double gLit = 794.419; // conductance at n = 1 (uS)
	double gamma = 0.722852; // conductance against free carriers
	// The panel's light against frequency: under elCornerHz the voltage the light law sees falls, to
	// (1 - elLowDepth) of the panel's at the lowest frequencies (0 Hz or depth 0: the light law alone).
	double elCornerHz = 144.199;
	double elLowDepth = 0.531509;
	// The panel's charge (above): q moves at elCharge times the light (volts a second at full light; 0:
	// the light law alone). It sees the voltage after the shelf.
	double elCharge = 1.38861e+07;
	// The panel's brightening above the shelf (above): over elHfCornerHz the voltage the light law sees
	// rises to (1 + elHfGain) of the panel's (0 Hz or gain 0: off).
	double elHfCornerHz = 2989.13;
	double elHfGain = 0.265772;
};

class T4Cell {
public:
	void setRate(double rate) { m_dt = 1 / rate; updateCoefficients(); }
	void setParams(const T4Params &p) { m_p = p; updateCoefficients(); }
	const T4Params &params() const { return m_p; }

	// Dark, traps empty (a unit switched on after hours).
	void reset() { m_light = m_n = m_m = m_low = m_q = m_hi = 0; }

	// One sample: the EL panel's voltage in, the photocell's conductance (uS) out.
	double step(double vEl)
	{
		double v = vEl;
		if (m_shelf) {
			m_low += m_lowCoef * (vEl - m_low);
			v -= m_p.elLowDepth * m_low;
		}
		if (m_hiShelf) {
			m_hi += m_hiCoef * (vEl - m_hi);
			v += m_p.elHfGain * (vEl - m_hi);
		}
		double b;
		if (m_p.elCharge > 0) {
			// the panel's charge (volts); the step is linearised-implicit (the conduction rises with the
			// voltage, so it is stable however fast the charge moves)
			const double vi = v - m_q;
			const double a = std::abs(vi);
			b = a > 1e-6 ? std::exp(-m_p.bEl / std::sqrt(a)) : 0.0;
			const double slope = a > 1e-6 ? b * m_p.bEl / (2 * a * std::sqrt(a)) : 0.0;
			const double k = m_dt * m_p.elCharge;
			m_q += k * (vi > 0 ? b : -b) / (1 + k * slope);
		} else {
			const double a = std::abs(v);
			b = a > 1e-6 ? std::exp(-m_p.bEl / std::sqrt(a)) : 0.0;
		}
		m_light += m_phosphor * (b - m_light);
		// the two carrier populations, semi-implicit (each loss implicit in its own population)
		const double capture = m_p.kTrap * (1 - m_m);
		const double release = m_m / m_p.tauTrap;
		const double n = (m_n + m_dt * (m_p.kGen * m_light + release)) / (1 + m_dt * (1 / m_p.tauFree + capture + m_p.kBi * m_n));
		const double m = (m_m + m_dt * m_p.kTrap * n) / (1 + m_dt * (m_p.kTrap * n + 1 / m_p.tauTrap));
		m_n = n;
		m_m = std::clamp(m, 0.0, 1.0);
		return conductance();
	}

	double conductance() const { return m_p.gDark + m_p.gLit * std::pow(std::max(m_n, 0.0), m_p.gamma); }
	double freeCarriers() const { return m_n; }
	double trapFill() const { return m_m; }
	double light() const { return m_light; }

	struct State {
		double light = 0, n = 0, m = 0, low = 0, q = 0, hi = 0;
	};
	State state() const { return {m_light, m_n, m_m, m_low, m_q, m_hi}; }
	void setState(const State &s) { m_light = s.light; m_n = s.n; m_m = s.m; m_low = s.low; m_q = s.q; m_hi = s.hi; }

private:
	void updateCoefficients()
	{
		m_phosphor = 1 - std::exp(-m_dt / m_p.tauPhosphor);
		m_shelf = m_p.elCornerHz > 0 && m_p.elLowDepth > 0;
		m_lowCoef = m_shelf ? 1 - std::exp(-2 * kPi * m_p.elCornerHz * m_dt) : 0;
		m_hiShelf = m_p.elHfCornerHz > 0 && m_p.elHfGain > 0;
		m_hiCoef = m_hiShelf ? 1 - std::exp(-2 * kPi * m_p.elHfCornerHz * m_dt) : 0;
	}

	T4Params m_p;
	double m_dt = 1.0 / 96000, m_phosphor = 0, m_lowCoef = 0, m_hiCoef = 0;
	bool m_shelf = false, m_hiShelf = false;
	double m_light = 0, m_n = 0, m_m = 0, m_low = 0, m_q = 0, m_hi = 0;
};

} // namespace la2a
