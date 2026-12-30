// N3220 6.7.11p12 and 6.5.17.2. An override cannot repair an incompatible pointer.
// FLAGS: -pedantic-errors
struct Slot { int key; int *target; };
struct Shelf { struct Slot slots[2]; int limit; };
long other = 4;
struct Shelf shelf = {
    .slots[1].target = &other, //! error
    .slots[1].target = 0
};
