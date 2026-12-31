// N3096 6.7.2.1p4. Omitting the name does not increase the maximum width.
struct Flags {
    bool active : 1;
    _Bool : 2;
};
//! error[ycxx]@4:13
//! error[gcc]@4:5
//! error[clang]@4:5
