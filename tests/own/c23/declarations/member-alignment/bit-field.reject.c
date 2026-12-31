// N3096 6.7.5 and N3220 6.7.6. A bit-field cannot have an alignment specifier.
struct State {
    alignas(8) unsigned int bits : 3;
};
//! error[ycxx]@3:5
//! error[gcc]@3:29
//! error[clang]@3:5
