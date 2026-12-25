// N3096 6.7.10. The third initializer exceeds the typedef bound.
typedef int Row[2];
static Row values = {1, 2, 3}; //! error:28
