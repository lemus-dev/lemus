#pragma once

namespace minimoog {

// What the board's iterative solves did (Board::solverStats), counted since the board was made.
// The circuits (core/circuit.h, every block): a sample whose Newton solve doesn't converge is
// redone in shorter steps (substepped, which also counts the steps an edge or a comparator's flip
// asks for); one that still doesn't converge in the shortest is done again from its start more
// carefully (retried: damped Newton, shorter steps still); one that fails even then is taken as it
// stands (failures). An operating point that doesn't converge leaves its block where it was
// (dcFailures). The board's own: the filter board's partitions passing their cut voltages at a
// reset until they agree (cutFailures: they didn't within the rounds allowed), and an oscillator's
// events within one sample past its limit (vcoOverflows: the rest of the sample dropped).
// tools/corners checks that failures, dcFailures, cutFailures and vcoOverflows stay at zero over
// the controls' extremes: an unconverged sample is silent in every other check
// (docs/improvements.md, 2026-11-17).
struct SolverStats {
	long solves = 0;       // steps of every block (at its own rate)
	long substepped = 0;   // samples taken in shorter steps
	long held = 0;         // of those, held in quarters because full steps kept failing (Circuit::step)
	long softened = 0;     // shortest steps that converged only with the comparators softened
	long retried = 0;      // samples that failed at every step size, done again more carefully
	long failures = 0;     // samples that didn't converge even then, taken as they stood
	long dcFailures = 0;   // operating points that didn't converge
	long cutFailures = 0;  // resets whose filter-board partitions didn't agree on their cuts
	long vcoOverflows = 0; // oscillator samples with more events than the block model takes
	SolverStats &operator+=(const SolverStats &o)
	{
		solves += o.solves;
		substepped += o.substepped;
		held += o.held;
		softened += o.softened;
		retried += o.retried;
		failures += o.failures;
		dcFailures += o.dcFailures;
		cutFailures += o.cutFailures;
		vcoOverflows += o.vcoOverflows;
		return *this;
	}
	bool clean() const { return failures == 0 && dcFailures == 0 && cutFailures == 0 && vcoOverflows == 0; }
};

} // namespace minimoog
