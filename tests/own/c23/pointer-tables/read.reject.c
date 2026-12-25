// N3096 6.6. Reading a pointer variable is not an address constant.
static int cell;
static int *base = &cell;
static int *slots[1] = {base}; //! error
