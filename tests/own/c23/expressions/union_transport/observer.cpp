extern "C" {
#include "api.h"
}

extern "C" int observe(U word, Bits bits) {
    if (word.y != 73419 || bits.code != 453217) return 1;
    word.y = -341;
    bits.code = 7;
    return word.y != -341 || bits.code != 7;
}

int main() {
    U first;
    first.x = -98731;
    Bits negative;
    negative.delta = -3051;
    if (read_x(first) != -98731 || read_delta(negative) != -3051) return 1;
    U a = echo_word(first);
    Bits b = echo_bits(negative);
    if (a.x != -98731 || b.delta != -3051) return 2;

    U second;
    second.y = 73419;
    Bits positive;
    positive.code = 453217;
    if (read_y(second) != 73419 || read_code(positive) != 453217) return 3;
    U c = echo_word(second);
    Bits d = echo_bits(positive);
    if (c.y != 73419 || d.code != 453217) return 4;
    if (forward(second, positive)) return 5;
    return second.y != 73419 || positive.code != 453217;
}
