// N3096 6.5.2.5 and 6.7.10. Empty scalar clauses occupy positions.
#include "api.h"
int middle(int n) {
    return (struct Point){{}, n, {},}.y;
}
