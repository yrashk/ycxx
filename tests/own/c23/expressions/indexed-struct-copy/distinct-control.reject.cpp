// [class.copy.assign]. Item has no assignment from Other.
#include "item.h"
struct Other { unsigned char bytes[3]; int value; };
int invalid(Item *a, const Other *b) {
    a[1] = b[0]; //! error
    return 0;
}
