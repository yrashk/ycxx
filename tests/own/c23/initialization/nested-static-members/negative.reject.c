// N3220 6.7.11p3. A negative index cannot select a member element.
// FLAGS: -pedantic-errors
struct Slot { int key; int *target; };
struct Shelf { struct Slot slots[2]; int limit; };
struct Shelf shelf = {
    .slots = { [-1] = { 3 } } //! error
};
