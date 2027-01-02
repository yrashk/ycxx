// N3096 6.5.3.2p1. An unevaluated operand still cannot address a bit-field.
struct Flags { unsigned int ready : 1; };
extern const struct Flags state;
static_assert(_Generic(&state.ready, default: 1));
//! error[ycxx]@4:31
//! error[gcc]@4:24
//! error[gcc]@4:15
//! error[clang]@4:24
