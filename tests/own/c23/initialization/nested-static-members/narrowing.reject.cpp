// [dcl.init.list] The C conversion of -1 to unsigned is narrowing in a C++ list.
struct Slot { unsigned int key; };
struct Shelf { Slot slots[2]; };
Shelf shelf = { .slots = { { .key = -1 } } }; //! error
