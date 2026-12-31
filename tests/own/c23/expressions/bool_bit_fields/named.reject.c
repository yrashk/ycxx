// N3096 6.7.2.1p4. A bool field has only one value bit.
struct Flags {
    bool active : 2;
};
//! error[ycxx]@3:19
//! error[gcc]@3:10
//! error[clang]@3:10
