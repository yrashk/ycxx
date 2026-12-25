// [basic.def.odr]. Matching widths do not permit a second C++ definition.
#define FIELD_BITS 0x18U
struct State { char prefix; int flags:FIELD_BITS; int count; };
struct State { char prefix; int flags:24; int count; }; //! error:8
