// N3096 6.7.2.1p4. Only the first zero width is permitted.
struct Marker {
    char first;
    unsigned : 0;
    unsigned stop : 0;
};
//! error[ycxx]@5:21
//! error[gcc]@5:14
//! error[clang]@5:14
