// [dcl.enum] and [dcl.link]. Exercise both directions with a shared fixed base.
extern "C" {
#include "api.h"
}

static_assert(sizeof(Reading) == 2);

extern "C" Reading mirror(enum Level value)
{
    if (value == Bottom) return Top;
    if (value == Top) return Bottom;
    if (value == Low) return High;
    if (value == High) return Low;
    return Zero;
}

int main()
{
    if (echo(Bottom) != -32768) return 1;
    if (echo(Low) != -7) return 2;
    if (echo(Zero) != 0) return 3;
    if (echo(High) != 13) return 4;
    if (echo(Top) != 32767) return 5;
    if (widen(Bottom) != -32768) return 6;
    if (widen(Low) != -7) return 7;
    if (widen(Zero) != 0) return 8;
    if (widen(High) != 13) return 9;
    if (widen(Top) != 32767) return 10;
    if (via_peer(Bottom) != 32767) return 11;
    if (via_peer(Low) != 13) return 12;
    if (via_peer(Zero) != 0) return 13;
    if (via_peer(High) != -7) return 14;
    if (via_peer(Top) != -32768) return 15;
    return 0;
}
