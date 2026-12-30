extern "C" {
#include "bindings.h"

int relay_readonly(int, int);
int relay_mutable(int, int);

#define relay_readonly cpp_relay_readonly
#define relay_mutable cpp_relay_mutable
#include "relay.run.c"
#undef relay_mutable
#undef relay_readonly
}

static Record record{0x100000051UL};
static constexpr unsigned int supplied[]{13U, 0x80000001U, 0xffffffffU};
static constexpr int converted[]{77, -2147483583, -1};
static int phase;
static int expected_code;
static int expected_mode;
static bool sequence_ok;

extern "C" unsigned int make_flags(int mode)
{
    sequence_ok &= ++phase == 1 && mode == expected_mode;
    return supplied[expected_mode];
}

extern "C" void *select_record(int code)
{
    sequence_ok &= ++phase == 2 && code == expected_code;
    return code != 0 ? &record : nullptr;
}

static bool matches(const Record *pointer, int flags, int code)
{
    return ++phase == 3 && sequence_ok && code == expected_code &&
           pointer == (code != 0 ? &record : nullptr) && flags == converted[expected_mode];
}

extern "C" int consume_readonly(const Record *pointer, int flags, int code)
{
    return matches(pointer, flags, code) ? -23 : 0;
}

extern "C" int consume_mutable(Record *pointer, int flags, int code)
{
    return matches(pointer, flags, code) ? 37 : 0;
}

static bool check_relay(decltype(&relay_readonly) relay, int status)
{
    for (int mode = 0; mode < 3; ++mode) {
        for (int code = -7; code <= 0; code += 7) {
            expected_code = code;
            expected_mode = mode;
            sequence_ok = true;
            phase = 0;
            if (relay(code, mode) != status || phase != 3)
                return false;
        }
    }
    return true;
}

int main()
{
    static_assert(sizeof(Flags) == 4 && sizeof(int) == 4);
    return !(check_relay(relay_readonly, -23) && check_relay(relay_mutable, 37) &&
             check_relay(cpp_relay_readonly, -23) && check_relay(cpp_relay_mutable, 37));
}
