// N3096 6.7.10. Members can be named in reverse declaration order.
#include "api.h"
void build(int n) {
    struct Range local = {.limit = n, .low = 13};
}
