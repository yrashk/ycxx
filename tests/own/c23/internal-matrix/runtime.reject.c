// N3096 6.6. Reading another static object is not a constant expression.
static int seed = 3;
static int table[2][2] = {{1}, {2, seed}}; //! error
