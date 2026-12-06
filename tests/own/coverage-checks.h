#ifndef YCXX_TEST_COVERAGE_CHECKS_H
#define YCXX_TEST_COVERAGE_CHECKS_H

// Report only after the checks finish so stdout I/O cannot change the behavior under test.
#ifdef YCXX_TEST_REPORT_CHECKS
extern "C" int printf(const char*, ...);
#endif

namespace ycxx_test {
inline bool report_check(const char* name, bool passed) noexcept {
#ifdef YCXX_TEST_REPORT_CHECKS
    printf("YCXX-CHECK %s %s\n", name, passed ? "PASS" : "FAIL");
#else
    (void)name;
#endif
    return passed;
}

template <unsigned Capacity> struct Checks {
    struct Result {
        const char* name;
        bool passed;
    };
    Result results[Capacity];
    unsigned count = 0;
    bool overflow = false;

    bool check(const char* name, bool passed) noexcept {
        for (unsigned i = 0; i != count; ++i) {
            const char* existing = results[i].name;
            const char* current = name;
            while (*current && *current == *existing) {
                ++current;
                ++existing;
            }
            if (*current == *existing) {
                results[i].passed = results[i].passed && passed;
                return passed;
            }
        }
        if (count < Capacity) results[count++] = {name, passed};
        else overflow = true;
        return passed;
    }

    bool fail_if(const char* name, bool failed) noexcept {
        check(name, !failed);
        return failed;
    }

    // The same exercise can run in a static_assert without a runtime recorder.
    static constexpr bool fail_if(Checks* checks, const char* name, bool failed) noexcept {
        return checks ? checks->fail_if(name, failed) : failed;
    }

    void report() const noexcept {
        for (unsigned i = 0; i != count; ++i)
            report_check(results[i].name, results[i].passed);
#ifdef YCXX_TEST_REPORT_CHECKS
        if (overflow) printf("YCXX-CHECK too many checks\n");
#endif
    }

    bool passed() const noexcept {
        if (overflow || count != Capacity) return false;
        for (unsigned i = 0; i != count; ++i)
            if (!results[i].passed) return false;
        return true;
    }
};
}

#endif
