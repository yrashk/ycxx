// N3096 6.7.2.1p3. An unnamed bit-field is not a named predecessor.
// FLAGS: -pedantic-errors
struct Empty {
    unsigned : 3;
    char bytes[];
};
//! error[ycxx]@5:15
//! error[gcc]@5:10
//! error[clang]@5:10
