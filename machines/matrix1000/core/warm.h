// Bringing a machine up as a new unit leaves the factory, and starting it: the firmware's own steps,
// run headless. A new unit: power on with Enter held (the owner's manual's re-initialization, p. 39),
// which on OS 1.11 runs the auto-calibration (oscillators, resonance, filters: test 0's routine,
// p. 38) and stores its corrections in battery RAM, then restarts itself onto patch 000.
#pragma once

#include "machine.h"

#include <functional>
#include <string>
#include <vector>

namespace matrix1000 {

// The file a factory state is kept in (Lemus's application folder, matrix1000/): the revision goes up
// whenever the analog model changes what the calibration stores, so an old one isn't reused.
// r2 (2026-12-12): calibrated on the model with R732 at 2.49k and the sleep fix; r1 holds an older
// model's calibration tables, so a unit that kept it would play with them.
// r3 (2026-12-13, 0.1.1): calibrated with the analog side at 2x (the tables move a few counts).
inline constexpr const char* kFactoryFile = "factory-r3.ram";
inline constexpr const char* kFactoryPatchesFile = "factory-r3-patches.ram"; // with banks 0-1 loaded

struct WarmUp
{
    bool ok = false;
    double seconds = 0;    // emulated
    uint8_t failures = 0;  // the calibration's BAD WAVE / RES / VCF bits (RAM $7225-$7227, or-ed)
    std::string display;   // what the display shows at the end, e.g. "000"
};

// From power-on with blank RAM to a re-initialized, calibrated unit on patch 000. `cancel` is polled.
// `patches`: a SysEx file of single patches (F0 10 06 01 <num> ... F7, owner's manual p. 42), the
// first hundred stored into bank 0 and the next into bank 1 (each preceded by Set Bank), received by
// the firmware through MIDI IN as from a librarian; empty: banks 0-1 stay blank.
WarmUp warmUp(Machine& m, const std::function<bool()>& cancel = {}, const std::vector<uint8_t>& patches = {});

// The single-patch messages of a SysEx file (F0 10 06 01 ... F7), in order.
std::vector<std::vector<uint8_t>> singlePatches(const std::vector<uint8_t>& sysex);

// Whether a battery RAM is a new unit's from before its first start was through: no calibration in any
// voice's table ($62A8-$62BB, and every $300 on; the firmware writes its own defaults there before it
// calibrates and never blanks them again, so a unit that is being recalibrated isn't one), and no
// patch stored in it. It plays nothing.
bool neverStarted(const std::vector<uint8_t>& ram);

// Power-on and the firmware's start (the version on the display, then the patch), the voices not computed.
void boot(Machine& m);

// The display's three digits as text ('?' for a pattern that isn't a digit or letter).
std::string displayText(const Machine& m);

} // namespace matrix1000
