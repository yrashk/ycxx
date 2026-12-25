// N3096 6.7.10. The unsigned index exceeds the fixed bound.
static int row[3] = {[4294967297ULL] = 7}; //! error:23
