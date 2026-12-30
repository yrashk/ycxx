// XFAIL: clang Clang omits the constant-expression check on the replaced row (#4686).
// N3220 6.7.11p5. Static storage requires constant expressions even in replaced rows.
// FLAGS: -pedantic-errors
struct Slot { int key; int *target; };
struct Shelf { struct Slot slots[2]; int limit; };
int source = 4;
struct Shelf shelf = {
    .slots[0] = { source }, //! error
    .slots[0] = {}
};
