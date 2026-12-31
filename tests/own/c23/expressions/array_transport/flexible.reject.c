// N3096 6.7.2.1p3. A flexible tail prevents use as an array element.
// FLAGS: -pedantic-errors
struct Item { int x; int y[]; };
struct Triple {
    struct Item elements[3];
};
//! error[ycxx]@5:5
//! error[gcc]@5:17
//! error[clang]@5:25
