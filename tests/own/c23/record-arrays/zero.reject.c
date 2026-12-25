// N3220 6.7.7.3p1. The constant extent evaluates to zero.
typedef struct { int id; } Item;
struct List {
    Item items[3 - 3];
};
//! error[gcc]@4:10
//! error[clang]@4:16
//! error[ycxx]@4:16
