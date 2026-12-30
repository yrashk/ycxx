// N3220 6.7.11p3. Index 2 lies outside a two-element member.
// FLAGS: -pedantic-errors
struct Slot { int key; int *target; };
struct Shelf { struct Slot slots[2]; int limit; };
struct Shelf shelf = {
    .slots[2].key = 4 //! error
};
