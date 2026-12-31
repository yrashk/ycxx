// N3096 6.4.1, 6.5.3.4 and 6.6. Alignment constants have unsigned type.
static_assert(alignof(char) == 1);
static_assert(_Alignof(const signed char) - 2 > 0);
static_assert(alignof(unsigned int) == _Alignof(volatile int));
enum { Whole = alignof(long int), Real = _Alignof(double) };
