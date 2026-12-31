extern "C" {
#include "api.h"
}

extern "C" void fill(Meter *p) {
    p->code = 31;
    p->delta = -513;
    p->check = 59;
    p->whole = 17;
}

int main() {
    Meter low{2, -1024, 63, 2};
    Meter high{31, 1023, 0, 4294967295u};
    if (signed_read(&low) != -1024 || signed_read(&high) != 1023) return 1;
    // Only the narrow unsigned operand promotes to int before subtraction.
    if (narrow_math(&low) != -3 || wide_math(&low) != 2147483645) return 2;
    if (narrow_math(&high) != 11 || wide_math(&high) != 2147483643) return 3;
    if (local_read() != -454) return 4;
    return low.code != 2 || low.check != 63 || high.delta != 1023;
}
