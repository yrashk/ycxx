#include "api.h"

void default_size(void) {
    reserve_bytes(sizeof(int) * Width);
}

void custom_size(int Width) {
    reserve_bytes(sizeof(int) * Width);
}

void narrowed(int value) {
    encode(value + Offset, value * Bias);
}

int selected(int use_width, int i) {
    reserve_bytes(use_width ? Width : i++);
    return i;
}
