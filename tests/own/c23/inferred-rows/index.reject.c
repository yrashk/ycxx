// N3096 6.7.10. Outer inference cannot enlarge the inner bound.
static int data[][2] = {[1][2] = 4}; //! error:29
