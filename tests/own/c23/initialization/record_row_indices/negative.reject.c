// N3096 6.7.10. An inferred bound does not permit negative indices.
#include "api.h"
void bad(void) {
    struct Entry rows[] = {
        [-1] = {7} //! error:10
    };
}
