#pragma once

#include <cstdint>

#include <algorithm>

namespace matrix1000 {

// What an iterative solve did, counted since the voice's prepare(). A solve that doesn't converge
// within its iterations is retried in shorter steps where the solver can (retried); one that still
// doesn't converge is taken as it stands and counted (failures). tools/corners checks that failures
// stay at zero over the controls' extremes: an unconverged step is silent in every other check
// (docs/improvements.md, 2026-11-16).
struct SolverStats
{
    int64_t solves = 0, retried = 0, failures = 0; // 64 bits: a Windows long would wrap in half an hour
    int64_t iterations = 0; // over all solves, the retries' included
    int worst = 0;       // the most iterations one solve (or one short step of a retry) took
    SolverStats& operator+=(const SolverStats& o)
    {
        solves += o.solves;
        retried += o.retried;
        failures += o.failures;
        iterations += o.iterations;
        worst = std::max(worst, o.worst);
        return *this;
    }
};

// A voice's solvers: the CEM3396's Newton on its filter cells and resonance loop, one solve a sample
// (vcf). The converters need none: their events are computed in closed form.
struct Solvers
{
    SolverStats vcf;
    int64_t failures() const { return vcf.failures; }
    Solvers& operator+=(const Solvers& o)
    {
        vcf += o.vcf;
        return *this;
    }
};

} // namespace matrix1000
