// [dcl.init.aggr] C++ designators name direct members.
// FLAGS: -pedantic-errors
struct Slot { unsigned int key; };
struct Shelf { Slot slots[2]; };
Shelf shelf = { .slots[1].key = 2 }; //! error
