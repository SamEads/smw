// smw_tests entry point. See render_tests.cpp / slope_tests.cpp / camera_tests.cpp / level_tests.cpp for the tests.
//
// Usage (from build/bin, so assets/ resolves; `ctest` in build/ does this):
//   ./smw_tests                  run everything
//   ./smw_tests rider            run tests whose name contains "rider"
// Environment:
//   SMW_TEST_TRACE=1             print per-tick traces
//   SMW_TEST_DUMP_DIR=<dir>      save the full composited frame of every tick as PNG
//                                (rider_sync_interp_off, player at subpixel 0.5)

#include <filesystem>

#include "assets.h"
#include "harness.h"
#include "sound.h"

using namespace test;

int main(int argc, char** argv)
{
    // Tests bonk blocks hundreds of times; keep the speakers out of it.
    Sound::setMuted(true);

    if (!std::filesystem::exists(GetAssetDirectory("levels/test.json")))
    {
        std::printf("assets/ not found from %s - run from build/bin (or via ctest)\n",
            std::filesystem::current_path().c_str());
        return 2;
    }

    std::vector<TestCase> tests = renderTests();
    for (auto& test : slopeTests())
        tests.push_back(test);
    for (auto& test : cameraTests())
        tests.push_back(test);
    for (auto& test : levelTests())
        tests.push_back(test);

    const char* filter = argc > 1 ? argv[1] : nullptr;
    int ran = 0, failedTests = 0;
    for (const auto& test : tests)
    {
        if (filter && !std::strstr(test.name, filter))
            continue;
        std::printf("[ RUN  ] %s\n", test.name);
        g_failuresThisTest = 0;
        test.run();
        ++ran;
        if (g_failuresThisTest == 0)
            std::printf("[  OK  ] %s\n", test.name);
        else
        {
            ++failedTests;
            std::printf("[ FAIL ] %s (%d failed checks)\n", test.name, g_failuresThisTest);
        }
    }

    std::printf("\n%d test(s), %d failed, %d checks, %d failed checks\n", ran, failedTests, g_checks, g_failures);
    return failedTests == 0 ? 0 : 1;
}
