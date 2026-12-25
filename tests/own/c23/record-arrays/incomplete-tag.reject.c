// N3220 6.7.7.3p1. The element must already be complete.
struct Item;
struct List {
    struct Item items[3];
};
//! error[gcc]@4:17
//! error[clang]@4:22
//! error[ycxx]@4:5
