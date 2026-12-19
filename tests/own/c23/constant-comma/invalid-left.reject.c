// N3096 6.5.16p2. The left operand must still satisfy assignment constraints.
static int value = 1 || (1 = 2, 3); //! error
