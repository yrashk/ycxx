// N3220 6.7.11p8. The array itself has no field named key.
// FLAGS: -pedantic-errors
struct Slot { int key; int *target; };
struct Shelf { struct Slot slots[2]; int limit; };
struct Shelf shelf = {
    .slots.key = 9 //! error
};
