extern "C" {
#include "contracts.h"

int guard_record(int, int);
}

static Record record{0x10000002bUL};
static constexpr unsigned int offered[]{13U, 0x80000001U, 0xffffffffU};
static constexpr int received[]{77, -2147483583, -1};
static constexpr Reply replies[]{ReplyReady, ReplyLow, ReplyHigh};
static int expected_code;
static int expected_mode;
static int phase;
static int releases;
static bool valid;

extern "C" unsigned int provision_flags(int mode)
{
    valid &= ++phase == 1 && mode == expected_mode;
    return offered[expected_mode];
}

extern "C" void *acquire_record(int code)
{
    valid &= ++phase == 2 && code == expected_code;
    return code == 0 ? nullptr : &record;
}

extern "C" Reply initialize_record(const Record *value, Report report, void *context, int flags)
{
    valid &= ++phase == 3 && value == (expected_code == 0 ? nullptr : &record) &&
             report == nullptr && context == nullptr && flags == received[expected_mode];
    return replies[expected_mode];
}

extern "C" void release_record(int code)
{
    ++releases;
    valid &= ++phase == 4 && code == expected_code && expected_mode != 0;
}

static int cpp_guard(int code, int mode)
{
    Flags comp_flags = 64U | provision_flags(mode);
    auto *selected = static_cast<const Record *>(acquire_record(code));
    if (static_cast<int>(initialize_record(selected, nullptr, nullptr, static_cast<int>(comp_flags))) !=
        static_cast<int>(ExpectedReply)) {
        release_record(code);
        return -17;
    }
    return 41;
}

static bool check_guard(auto guard)
{
    constexpr int codes[]{0, -7};
    for (int code : codes) {
        for (int mode = 0; mode < 3; ++mode) {
            expected_code = code;
            expected_mode = mode;
            phase = 0;
            releases = 0;
            valid = true;
            const bool taken = mode != 0;
            const int result = guard(code, mode);
            if (!valid || result != (taken ? -17 : 41) || releases != int(taken) || phase != (taken ? 4 : 3))
                return false;
        }
    }
    return true;
}

int main()
{
    static_assert(sizeof(Reply) == sizeof(int) && sizeof(Flags) == 4);
    return !(check_guard(guard_record) && check_guard(cpp_guard));
}
