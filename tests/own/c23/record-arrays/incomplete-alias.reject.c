// N3220 6.7.7.3p1. The earlier typedef still names an incomplete type.
typedef struct Item Entry;
struct List {
    Entry items[3];
};
//! error[gcc]@4:11
//! error[clang]@4:16
//! error[ycxx]@4:5
