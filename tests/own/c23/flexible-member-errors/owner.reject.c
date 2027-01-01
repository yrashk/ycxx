// N3096 6.7.2.1p3. A union cannot have a flexible array member.
// FLAGS: -pedantic-errors
union Row {
    int count;
    int a[];
};
//! error[gcc]@5:9
//! error[clang]@5:9
//! error[ycxx]@5:10
