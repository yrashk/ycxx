// N3096 6.7.2.1p4. The selected arm exceeds the width of unsigned int.
enum { Extra = 1 };
struct Entry {
    unsigned int code : Extra ? 33 : 8;
};
//! error[ycxx]@4:25
//! error[gcc]@4:18
//! error[clang]@4:18
