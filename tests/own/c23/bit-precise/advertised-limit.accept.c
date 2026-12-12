#include <limits.h>

static_assert(BITINT_MAXWIDTH >= ULLONG_WIDTH);
typedef unsigned _BitInt(ULLONG_WIDTH) GuaranteedWidth;
typedef unsigned _BitInt(BITINT_MAXWIDTH) AdvertisedWidth;
extern GuaranteedWidth *guaranteed;
extern AdvertisedWidth *advertised;

// The standard int rank wins at equal width. Only unsigned int can hold
// the full ranges of both operands, so the result has that type.
static_assert(_Generic(0 + (unsigned _BitInt(INT_WIDTH))0, unsigned int: 1, default: 0));
