// [dcl.init] and [class.copy.ctor]. Row has no conversion from Other.
#include "row.h"
struct Other { unsigned char code[3]; int key; };
int invalid(const Other *p) {
    Row row = p[1]; //! error
    return row.key;
}
