extern "C" {
#include "signals.h"

int equal_response(int);
int unequal_response(int);
}

namespace {
int calls;
int last_code;

int cpp_equal(int code)
{
    return static_cast<int>(fetch_response(code)) == static_cast<int>(ExpectedResponse) ? 37 : 41;
}
}

extern "C" Reply fetch_response(int code)
{
    ++calls;
    last_code = code;
    if (code < 0)
        return ResponseMatch;
    if (code == 0)
        return ResponseLow;
    return ResponseHigh;
}

int main()
{
    if (equal_response(-71) != 37 || calls != 1 || last_code != -71)
        return 1;
    if (equal_response(73) != 41 || calls != 2 || last_code != 73)
        return 2;
    if (unequal_response(-79) != 47 || calls != 3 || last_code != -79)
        return 3;
    if (unequal_response(0) != 43 || calls != 4 || last_code != 0)
        return 4;
    if (cpp_equal(-83) != 37 || calls != 5 || last_code != -83)
        return 5;
    return 0;
}
