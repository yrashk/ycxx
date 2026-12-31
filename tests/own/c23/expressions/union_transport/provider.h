#include "api.h"

union U echo_word(union U value) {
    return value;
}

union Bits echo_bits(union Bits value) {
    return value;
}

int read_x(union U value) {
    return value.x;
}

int read_y(union U value) {
    return value.y;
}

int read_delta(union Bits value) {
    return value.delta;
}

int read_code(union Bits value) {
    return value.code;
}

int forward(union U word, union Bits bits) {
    if (observe(word, bits)) return 1;
    return word.y != 73419 || bits.code != 453217;
}
