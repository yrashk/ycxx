// N3220 6.2.7p1 and 6.7.3.4p1. Widths compare by value after macro expansion.
#define FIELD_BITS 0x18U
struct State { char prefix; const volatile int flags:FIELD_BITS; int count; };
struct State { char prefix; const volatile int flags:24; int count; };
