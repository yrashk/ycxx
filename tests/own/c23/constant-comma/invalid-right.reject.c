// N3096 6.5.3.2p2. The right operand still requires a pointer for indirection.
static int value = 0 ? 1, *2 : 3; //! error
