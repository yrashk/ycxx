// N3096 6.7.2.1p4. Only an unnamed declarator may have zero width.
struct Flags {
    unsigned int low : 3, : 0, high : 0;
};
//! error[ycxx]@3:39
//! error[gcc]@3:32
//! error[clang]@3:32
