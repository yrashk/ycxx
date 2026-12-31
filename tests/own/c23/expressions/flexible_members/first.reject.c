// N3096 6.7.2.1p3. A flexible array needs a named predecessor.
struct Empty {
    char bytes[];
};
//! error[ycxx]@3:15
//! error[gcc]@3:10
//! error[clang]@3:10
