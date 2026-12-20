// N3096 6.7.10. An override cannot repair an undeclared name.
static int row[2] = {[1] = missing, [1] = 7}; //! error
