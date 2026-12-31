// N3096 6.6 and 6.7.2.1p4. Adding a constant does not make a variable an ICE.
extern int width;
struct Entry {
    unsigned int code : width + 1;
};
//! error[ycxx]@4:25
//! error[gcc]@4:18
//! error[clang]@4:25
