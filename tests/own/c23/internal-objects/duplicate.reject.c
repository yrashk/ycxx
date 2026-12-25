// N3096 §6.9p3. Only one definition may provide an initializer.
static int total = 4;
static int total = 4; //! error@3:12
