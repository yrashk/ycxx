// N3096 6.7.2.1p4. unsigned int has 32 bits on AMD64 and AAPCS64.
struct Marker {
    char first;
    unsigned int : 33;
    char last;
};
//! error[ycxx]@4:20
//! error[gcc]@4:5
//! error[clang]@4:5
