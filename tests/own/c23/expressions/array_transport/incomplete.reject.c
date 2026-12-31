// N3096 6.7.6.2. A later completion cannot supply the element size here.
struct Item;
struct Pair {
    struct Item elements[2];
};
struct Item { int x; int y; };
//! error[ycxx]@4:5
//! error[gcc]@4:17
//! error[clang]@4:25
