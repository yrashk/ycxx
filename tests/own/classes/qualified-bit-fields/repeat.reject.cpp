// XFAIL: ycxx does not yet accept cv-qualified C++ bit-fields (#307).
// [basic.def.odr]. Matching widths do not permit a second C++ definition.
#define FIELD_BITS 0x18U
struct State { char prefix; const volatile int flags:FIELD_BITS; int count; };
struct State { char prefix; const volatile int flags:24; int count; }; //! error:8
