// N3220 6.7.3.2p11 and 6.7.7.3p2. The object value cannot determine a member bound.
typedef struct { int id; } Item;
int count;
struct List {
    Item items[count];
};
//! error[gcc]@5:10
//! error[clang]@5:10
//! error[ycxx]@5:16
