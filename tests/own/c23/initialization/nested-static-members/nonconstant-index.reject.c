// N3220 6.7.11p7. An object with a known initial value is not an ICE.
// FLAGS: -pedantic-errors
struct Slot { int key; int *target; };
struct Shelf { struct Slot slots[2]; int limit; };
int index_value = 1;
struct Shelf shelf = {
    .slots[index_value].key = 8 //! error
};
