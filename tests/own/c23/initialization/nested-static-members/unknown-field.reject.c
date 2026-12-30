// N3220 6.7.11p8. The selected slot has no field named limit.
// FLAGS: -pedantic-errors
struct Slot { int key; int *target; };
struct Shelf { struct Slot slots[2]; int limit; };
struct Shelf shelf = {
    .slots[0].limit = 1 //! error
};
