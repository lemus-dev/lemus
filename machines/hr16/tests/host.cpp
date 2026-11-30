// The HR-16 through Lemus (tests/hr16_host_checks.h). The ROMs come from the private folder;
// without them these checks are skipped.
#include "hr16_host_checks.h"

LEMUS_HOST_TEST(hr16)
{
	hr16test::run("hr16", hr16::Model::Hr16, "HR-16", {"hr16-v2.0.bin", "2-27-0004.u16", "2-27-0003.u15", "hd44780_a00.bin"});
}
