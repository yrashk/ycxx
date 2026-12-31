// N3220 6.5.3.3 and 6.5.17.2. Adding const cannot change the integer type.
#include "api.h"
int bad(Compare cmp, int *left) {
    unsigned int right = 2;
    return cmp(left, &right); //! error:22
}
