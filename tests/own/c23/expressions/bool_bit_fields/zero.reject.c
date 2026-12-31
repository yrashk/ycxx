// N3096 6.7.2.1p4. A zero-width separator must be unnamed.
struct Flags {
    _Bool active : 0;
};
//! error[ycxx]@3:20
//! error[gcc]@3:11
//! error[clang]@3:11
