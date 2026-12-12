#pragma once

namespace proone {

// What the iterative solves did, counted since prepare(): the CEM3320's resonance loop (Newton per
// internal sample), the VCA's control current through Q104, the PITCH wheel's deadband diodes, the
// expo converters' calibration. A solve that doesn't converge in its iterations is done again a
// surer way: the VCF's sample in shorter steps (retried); the junction loops by Newton on the
// junction's voltage. One that still doesn't converge is accepted as it stands and counted
// (failures). tools/corners checks that failures stay at zero over the controls' extremes: an
// unconverged sample is silent in every other check (docs/improvements.md, 2026-11-16).
struct SolverStats {
	long solves = 0, retried = 0, failures = 0;
	SolverStats &operator+=(const SolverStats &o)
	{
		solves += o.solves;
		retried += o.retried;
		failures += o.failures;
		return *this;
	}
};

} // namespace proone
