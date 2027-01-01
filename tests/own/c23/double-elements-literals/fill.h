#include "api.h"

void fill(struct Samples *p)
{
    p->d[0] = 4.2;
    p->d[1] = 42.;
    p->d[2] = 8.;
    p->d[3] = 5.;
    p->d[4] = 1.0000000000000002;
    p->d[5] = 1.7976931348623157e308;
}
