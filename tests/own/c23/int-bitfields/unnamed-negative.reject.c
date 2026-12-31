// N3096 6.7.2.1p4. The nonnegative width constraint also covers unnamed fields.
struct Marker {
    char first;
    signed int : -1;
    char last;
};
//! error[ycxx]@4:18
//! error[gcc]@4:5
//! error[clang]@4:5
