// The HR-16:B through Lemus (machines/hr16/tests/hr16_host_checks.h). The ROMs come from the
// private folder; without them these checks are skipped.
#include "hr16/tests/hr16_host_checks.h"

LEMUS_HOST_TEST(hr16b)
{
	hr16test::run("hr16b", hr16::Model::Hr16b, "HR-16:B", {"2-19-0256-v200.u11", "2-27-0008.u16", "2-27-0007.u15", "hd44780_a00.bin"});
}
