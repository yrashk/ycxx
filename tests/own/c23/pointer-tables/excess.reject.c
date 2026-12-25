// N3096 6.7.10. A positional element cannot follow the last slot.
static int cell;
static int *slots[2] = {[1] = &cell, nullptr}; //! error
