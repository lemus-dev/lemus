#include "machine.h"

#include <string>

// The TR-606's factory rhythms: the owner's manual's "Sample Rhythms" (Advanced Course pp.34-40),
// read off its step charts (a dot a hit; some spot-checked against the notation above them). The
// manual gives 21 rhythms on 34 patterns: some come as a chain of two or three bars, and 9, 16 and 19
// have a second chart beside the first. The unit holds 32, and a chain has to sit within a block of
// four (1-4, 5-8, 9-12, 13-16), so 19's second chart (two bars) is left out; the rest go in by
// number, except 17 BOOGIE, which takes the one place left on II-13. The manual doesn't say where
// any of them go, nor that a unit left the factory with them: they are here so a new instance plays
// something. The tracks are left empty.
//
// A row is an instrument, a character a step (`x` a hit), the row's length the pattern's last step.

namespace tr606 {
namespace {

struct Chart {
	int group; // 0 = I, 1 = II
	int key;   // 0-15 = 1-16
	int scale; // 1-4
	const char *rows;
};

const Chart kCharts[] = {
	{0, 0, 1, "BD x...x...x...x.x. SD x...x...x...x.x. AC ..............x."}, // I-1: 1. TANGO [p.34]
	{0, 1, 1, "BD x.....x.x...x... SD ..xxx.....x...x. CH x.x.x.x.x.x.x.x. AC x.......x......."}, // I-2: 2. ENKA [p.34]
	{0, 2, 1, "BD x.....x.x.....x. SD x..xx.x.x..xx.x. CH x...x...x...x... AC ......x.......x."}, // I-3: 3. HABANERA [p.34]
	{0, 3, 1, "BD x.....x.x.....x. LT ............x.x. HT ......x.x....... OH x...x...x...x... CH x.x.x.x.x.x.x.x. AC x.....x.x.....x."}, // I-4: 4. MAMBO [p.34]
	{0, 4, 1, "BD x......xx....... SD ....x.......x... OH .............x.. CH x.x.x.x.x.x.x.x. AC x...x...x...xx.."}, // I-5: 5. DISCO [p.35]
	{0, 5, 1, "BD x.....x.x....... SD ....x.x.....x... CH x.x.x.x.x.x.x.x. AC x.....x.x...x..."}, // I-6: 6. ROCK'N ROLL [p.35]
	{0, 6, 1, "BD .x...x...x.x.x.. SD x..xx..xx......x OH .x...x...x.x.x.. CH x.x...x...x.x.x. AC xx..xx..xx.....x"}, // I-7: 7. INTRO/FILLIN [p.35]
	{0, 7, 1, "BD x...x...x...x... SD xxxx....xx...... LT ............xxxx HT ....xxxx..xx.... AC x...x...x...x..."}, // I-8: 8. INTRO/FILLIN [p.35]
	{0, 8, 1, "BD x..xx..xx..xx..x SD x..x..x...x..x.. OH ..x......x....xx CH xxxxxxxxxxxxxxxx AC ..x....x.x.....x"}, // I-9: 9. BOSSA NOVA [p.36]
	{0, 9, 1, "BD x..xx..xx..xx..x SD x.x..x..x..x..x. OH .x.....x.x...x.x CH xxxxxxxxxxxxxxxx AC .x.....x.x...x.x"}, // I-10: 9. BOSSA NOVA, the second chart [p.36]
	{0, 10, 2, "BD x.............x. SD ........x....... OH ....x.......x... CH x.x...x.xxx...x. AC x...x...x...x..."}, // I-11: 10. ROCK, 1st bar [p.36]
	{0, 11, 2, "BD x...x.....x..... SD ........x...xxx. OH ....x.......x... CH x.x...x.x.x..xxx AC x...x...x.x.x..."}, // I-12: 10. ROCK, 2nd bar [p.36]
	{0, 12, 2, "BD x............... SD ....x.....x..... OH x............... CH .xxx..x.x.x.x.x. AC x.......x......."}, // I-13: 11. ROCK, 1st bar [p.36]
	{0, 13, 2, "BD ........x....... SD x............... OH ....x.......x... CH x.x...x.x.x...x. AC x.......x......."}, // I-14: 11. ROCK, 2nd bar [p.36]
	{0, 14, 2, "SD xxxxx.x.x.x.x.x. AC x.......x......."}, // I-15: 12. INTRO/FILLIN, 1st bar [p.37]
	{0, 15, 2, "BD ....x.x.....x.x. SD x............... LT ..........x..... HT ..x.....x....... AC x.....x.x.....x."}, // I-16: 12. INTRO/FILLIN, 2nd bar [p.37]
	{1, 0, 3, "BD x....xx...xx SD ...x.....x.. CH xxxxxxxxxxxx AC x..x..x..x.."}, // II-1: 13. SLOW ROCK [p.37]
	{1, 1, 3, "BD x.......xx.. SD ..x..xxxx..x CH x.xx.xx.xx.x AC ..x...x....x"}, // II-2: 14. ROCK 7/4, 1st bar [p.37]
	{1, 2, 3, "BD ........x SD .x.x.xxxx CH x.xx.xx.x AC ..xx.xx.."}, // II-3: 14. ROCK 7/4, 2nd bar [p.37]
	{1, 3, 3, "BD x....xx..... SD ...x.....x.. CH x.xx.xx.xx.x AC x..x..x..x.."}, // II-4: 15. SHUFFLE [p.37]
	{1, 4, 3, "BD x.......xx..x.. SD ..x...x...xx.xx CY x.x..xx.xx..x.. AC x.x...x..x.xx.x"}, // II-5: 16. ROCK 5/4 [p.38]
	{1, 5, 3, "BD x.......xx..x.. SD ..x...x...xx... LT .............xx CY x.x..xx.xx..x.. AC x.x...x..x.xx.x"}, // II-6: 16. ROCK 5/4, the second chart [p.38]
	{1, 6, 4, "BD x........... SD ......x..... OH x........... CH .xxxxxxxxxxx AC x.....x....."}, // II-7: 18. ROCK, 1st bar [p.38]
	{1, 7, 4, "BD x......x.... SD ......x..... OH x........... CH .xxxxxxxxxxx AC x.....x....."}, // II-8: 18. ROCK, 2nd bar [p.38]
	{1, 8, 4, "BD x..........x SD ......x..... CH x..x.....x.. AC x..x..x..x.."}, // II-9: 19. ROCK, 1st bar [p.39]
	{1, 9, 4, "BD x..........x SD ......x..x.. OH ...........x CH ...x.....x.. AC x.....x..x.x"}, // II-10: 19. ROCK, 2nd bar [p.39]
	{1, 10, 2, "SD xxxxxxxxxxxxxxx. AC x..............."}, // II-11: 20. RHYTHM used over 2 scales, 1st bar [p.39]
	{1, 11, 4, "BD ......x..... LT ...xxx...... HT xxx......... CY ......x..... AC x.....x....."}, // II-12: 20. RHYTHM used over 2 scales, 2nd bar [p.39]
	{1, 12, 3, "BD x.....x.x... SD ...x.....x.. OH x..x..x..x.. AC x.....x....."}, // II-13: 17. BOOGIE [p.38]
	{1, 13, 1, "BD x... OH ..x. CH xx.. AC ..x."}, // II-14: 21. RHYTHM used over 2 scales, 1st bar [p.40]
	{1, 14, 4, "SD x..... OH ...x.. CH xxx... AC ...x.."}, // II-15: 21. RHYTHM used over 2 scales, 2nd bar [p.40]
	{1, 15, 2, "BD x...x........... SD ........x....... LT ............x... HT ..........x..... OH ........x....... CH xxxxxxxx....x.xx AC ....x.......x..."}, // II-16: 21. RHYTHM used over 2 scales, 3rd bar [p.40]
};

const char *const kRowNames[8] = {"BD", "SD", "LT", "HT", "CY", "OH", "CH", "AC"}; // the kBit order

// The RAM (docs/firmware.md): IC7 holds the steps, one nibble each for AC BD SD LT (8 4 2 1) and,
// at A9, for HT CY OH CH; IC8 each pattern's scale (by its own code) and last step - 1.
constexpr int kA9[8] = {0, 0, 0, 1, 1, 1, 1, 0}; // kBit order
constexpr uint8_t kNibble[8] = {4, 2, 1, 8, 4, 2, 1, 8};
constexpr uint8_t kScaleCode[4] = {5, 2, 7, 3};

} // namespace

std::vector<Machine::Factory> Machine::factoryRhythms()
{
	std::vector<Factory> out;
	for (const auto &c : kCharts) {
		Factory f{c.group, c.key, c.scale, {}};
		const char *p = c.rows;
		while (*p != 0) {
			while (*p == ' ')
				++p;
			const char *name = p;
			while (*p != ' ' && *p != 0)
				++p;
			const std::string row(name, size_t(p - name));
			uint16_t bit = 0;
			for (int i = 0; i < 8; ++i)
				if (row == kRowNames[i])
					bit = uint16_t(1u << i);
			while (*p == ' ')
				++p;
			size_t step = 0;
			for (; *p != ' ' && *p != 0; ++p, ++step) {
				if (f.steps.size() <= step)
					f.steps.resize(step + 1, 0);
				if (*p != '.')
					f.steps[step] |= bit;
			}
		}
		out.push_back(std::move(f));
	}
	return out;
}

void Machine::writeFactoryRhythms()
{
	m_xram.fill(0);
	for (const auto &f : factoryRhythms()) {
		const int base = f.key << 4 | f.group << 8;
		for (size_t s = 0; s < f.steps.size(); ++s)
			for (int i = 0; i < 8; ++i)
				if (f.steps[s] & (1u << i))
					m_xram[size_t(base | int(s) | kA9[i] << 9)] |= kNibble[i];
		m_xram[size_t(1024 + (base | 0xe))] = kScaleCode[f.scale - 1];
		m_xram[size_t(1024 + (base | 0xf))] = uint8_t(f.steps.size() - 1);
	}
}

} // namespace tr606
