// N3096 6.2.7 and 6.8.6.4. Independent declarations preserve tag, field names and order.
#include "api.h"

typedef int Coordinate;
struct Pair { Coordinate x, y; };
int difference(struct Pair);

struct Pair exchange(struct Pair input)
{
    int delta = difference(input);
    return (struct Pair){delta, BIAS};
}
