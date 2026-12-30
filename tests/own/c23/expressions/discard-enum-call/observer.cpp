extern "C" {
#include "contracts.h"

int discard_reply(int);
int discard_guarded_reply(int, int);
}

static int calls;
static int expected_code;
static bool valid;

extern "C" Reply publish_reply(int *observed, int code, int stamp)
{
    ++calls;
    valid &= observed && code == expected_code && stamp == DispatchStamp;
    if (observed) {
        valid &= *observed == code;
        *observed += stamp;
    }
    return code < 0 ? ReplyLow : ReplyHigh;
}

static int cpp_discard(int code)
{
    int observed = code;
    publish_reply(&observed, observed, DispatchStamp);
    return observed;
}

int main()
{
    static_assert(sizeof(Reply) == sizeof(int));
    constexpr int codes[]{-71, 0, 73};
    for (int code : codes) {
        calls = 0;
        expected_code = code;
        valid = true;
        if (discard_reply(code) != code + DispatchStamp || calls != 1 || !valid)
            return 1;
        if (discard_guarded_reply(code, 0) != code || calls != 1 || !valid)
            return 2;
        if (discard_guarded_reply(code, 1) != code + DispatchStamp || calls != 2 || !valid)
            return 3;
        if (cpp_discard(code) != code + DispatchStamp || calls != 3 || !valid)
            return 4;
    }
    return 0;
}
