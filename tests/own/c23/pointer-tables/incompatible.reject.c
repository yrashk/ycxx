// N3096 6.5.16.1. Distinct pointed-to integer types are incompatible.
static short cell;
static int *slots[] = {&cell}; //! error
