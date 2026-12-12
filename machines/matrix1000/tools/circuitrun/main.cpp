// matrix1000circuitrun: the model's blocks alone, for tools/spice/suite.py.
//
//   dac                          ANG for codes 0..4095 step 256 in the four ranges: "code r1 r2 volts"
//   wave                         the WAVE line for the four L3 bit pairs: "q4 q5 volts"
//   filter RATE FREQ RES HZ AMP  the filter driven by a sine (volts at the cells' scale), 0.4 s:
//                                prints "t u y4" every sample of the last 0.05 s
//   kick RATE FREQ RES           the filter from a 1 mV step at the cells, 0.3 s: "t y4"
//   converter RATE VWF RT PERIOD HOLD VPW   a ramp reset every PERIOD s, held HOLD s: "t ramp sloped pulse"
#include "matrix1000/core/cem3396.h"
#include "matrix1000/core/machine.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using namespace matrix1000;

int main(int argc, char** argv)
{
    if (argc < 2)
        return 1;
    const std::string mode = argv[1];
    if (mode == "dac")
    {
        std::vector<uint8_t> os(0x8000), patches(0x10000);
        Machine m(os.data(), patches.data());
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c <= 4096; c += 256)
                std::printf("%d %d %d %.6f\n", std::min(c, 4095), r & 1, r >> 1, m.dacVolts(std::min(c, 4095), r & 1, r >> 1));
        return 0;
    }
    if (mode == "sh" && argc == 3)
    {
        // A cell charged to 3 V for 100 us, then left: the smoothed node, as the machine steps it.
        const double rate = std::atof(argv[2]), dt = 1 / rate;
        std::vector<uint8_t> os(0x8000), patches(0x10000);
        Machine m(os.data(), patches.data());
        const double ch = m.cHeld, co = m.cOut, decay = std::exp(-dt / (m.rSmooth * ch * co / (ch + co)));
        CvCell c;
        for (long i = 0; i < long(0.02 * rate); ++i)
        {
            const double t = double(i) * dt;
            if (t < 100e-6)
                c.charge(3.0, std::min(dt, 100e-6 - t), 1 / (m.dac.rOn * ch), 1 / (m.dac.rOn * co), false);
            c.relax(decay, ch / (ch + co), co / (ch + co), 0);
            std::printf("%.9f %.6f\n", t + dt, c.out);
        }
        return 0;
    }
    if (mode == "wave")
    {
        for (int b = 0; b < 4; ++b)
            std::printf("%d %d %.6f\n", b & 1, b >> 1, Machine::waveLevel(b & 1, b >> 1));
        return 0;
    }
    if (mode == "filter" && argc == 7)
    {
        const double rate = std::atof(argv[2]), freq = std::atof(argv[3]), res = std::atof(argv[4]), hz = std::atof(argv[5]), amp = std::atof(argv[6]);
        Cem3396 c;
        c.params.noiseCells = 0;
        c.prepare(rate);
        const long n = long(0.4 * rate);
        for (long i = 0; i < n; ++i)
        {
            const double t = double(i) / rate;
            const double u = amp * std::sin(2 * M_PI * hz * t);
            c.filter(u, freq, res);
            if (t >= 0.35)
                std::printf("%.9f %.9e %.9e\n", t, u, c.cell(3));
        }
        return 0;
    }
    if (mode == "kick" && argc == 5)
    {
        const double rate = std::atof(argv[2]), freq = std::atof(argv[3]), res = std::atof(argv[4]);
        Cem3396 c;
        c.params.noiseCells = 0;
        c.prepare(rate);
        const long n = long(0.3 * rate);
        for (long i = 0; i < n; ++i)
        {
            c.filter(1e-3, freq, res);
            std::printf("%.9f %.9e\n", double(i) / rate, c.cell(3));
        }
        return 0;
    }
    if (mode == "converter" && argc == 8)
    {
        const double rate = std::atof(argv[2]), vwf = std::atof(argv[3]), rt = std::atof(argv[4]), period = std::atof(argv[5]),
                     hold = std::atof(argv[6]), vpw = std::atof(argv[7]);
        Converter cv;
        cv.reset();
        const double dt = 1 / rate;
        double next = period;
        const long n = long(4 * period * rate);
        for (long i = 0; i < n; ++i)
        {
            const double t0 = double(i) * dt;
            double resets[4];
            int k = 0;
            while (next < t0 + dt && k < 4)
            {
                resets[k++] = (next - t0) / dt;
                next += period;
            }
            double s, p;
            cv.process(dt, vwf / (rt * 3.3e-9), resets, k, hold, vpw, std::numeric_limits<double>::quiet_NaN(), s, p);
            std::printf("%.9f %.6f %.6f %.6f\n", t0 + dt, cv.ramp(), s, p);
        }
        return 0;
    }
    std::fprintf(stderr, "unknown mode\n");
    return 1;
}
