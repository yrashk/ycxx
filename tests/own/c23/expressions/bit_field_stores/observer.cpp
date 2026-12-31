extern "C" {
#include "api.h"
}

int main() {
    Sample s{5, 0, 0, 21, 37, 41};
    write_pair(&s, -1, -512);
    if (s.bits != 1023 || s.delta != -512 || s.lead != 5 || s.tail != 21) return 1;
    if (s.whole != 37 || s.mirror != 41) return 2;

    chain_bits(&s, 1027);
    if (s.mirror != 3 || s.bits != 3 || s.delta != -512 || s.lead != 5) return 3;
    // Supported targets interpret the low ten bits of 751 as signed -273.
    chain_delta(&s, 751);
    if (s.mirror != -273 || s.delta != -273 || s.bits != 3 || s.tail != 21) return 4;

    if (set_bits(&s, -2) != 1022 || s.bits != 1022 || s.delta != -273) return 5;
    if (set_delta(&s, 1023) != -1 || s.delta != -1 || s.bits != 1022) return 6;
    if (s.whole != 37 || set_whole(&s, 4294967295u) != 4294967295u) return 7;
    if (s.whole != 4294967295u || s.mirror != -273) return 8;
    // The narrow assignment promotes to int. The full-width one converts -1 to unsigned.
    if (compare_bits(&s, 1033) != 0 || s.bits != 9) return 9;
    if (compare_whole(&s, 1033) != 1 || s.whole != 1033) return 10;
    return s.lead != 5 || s.tail != 21 || s.bits != 9 || s.delta != -1;
}
