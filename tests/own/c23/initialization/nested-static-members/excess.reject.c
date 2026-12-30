// N3220 6.7.11p3,21. The inner brace pair cannot supply the enclosing limit.
// FLAGS: -pedantic-errors
struct Slot { int key; int *target; };
struct Shelf { struct Slot slots[2]; int limit; };
struct Shelf shelf = {
    .slots = { [1].target = 0, 7 } //! error
};
