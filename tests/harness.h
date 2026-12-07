#pragma once

// Minimal shared test harness for smw_tests: check() records a failure and
// keeps going; main.cpp runs every registered test and reports.

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <vector>

namespace test
{
    inline int g_checks = 0;
    inline int g_failures = 0;
    inline int g_failuresThisTest = 0;
    constexpr int MAX_REPORTED_FAILURES = 12;

    inline bool check(bool condition, const char* fmt, ...)
    {
        ++g_checks;
        if (condition)
            return true;

        ++g_failures;
        if (++g_failuresThisTest <= MAX_REPORTED_FAILURES)
        {
            std::printf("    FAIL: ");
            va_list args;
            va_start(args, fmt);
            std::vprintf(fmt, args);
            va_end(args);
            std::printf("\n");
        }
        else if (g_failuresThisTest == MAX_REPORTED_FAILURES + 1)
        {
            std::printf("    (further failures in this test suppressed)\n");
        }
        return false;
    }

    inline bool traceEnabled()
    {
        const char* value = std::getenv("SMW_TEST_TRACE");
        return value && *value && std::strcmp(value, "0") != 0;
    }

    struct TestCase
    {
        const char* name;
        std::function<void()> run;
    };

    // Each test file exposes its list; main.cpp runs them all.
    std::vector<TestCase> renderTests();
    std::vector<TestCase> slopeTests();
    std::vector<TestCase> cameraTests();
    std::vector<TestCase> levelTests();
}
