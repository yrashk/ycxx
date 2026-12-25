// N3096 6.5.16.1 and 6.7.10. The initializer cannot discard const.
static const int cell = 11;
static int *slots[2] = {nullptr, &cell}; //! error
