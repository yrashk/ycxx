// N3220 6.7.7.3p1. A complete tagged element still requires a positive extent.
struct Item { int id; };
struct List {
    struct Item items[2 - 4];
};
//! error[gcc]@4:17
//! error[clang]@4:23
//! error[ycxx]@4:23
