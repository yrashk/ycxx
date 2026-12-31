// N3096 6.5.2.1p1. The pointer field needs an integer index.
#include "api.h"
int bad(struct Counters *p, int *i) {
    return p->words[i]++; //! error:20
}
