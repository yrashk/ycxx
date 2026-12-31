// [dcl.enum] and [expr.ass]. Assignment from int needs an explicit conversion.
#include "api.h"
int bad(int input) {
    Delivery value;
    value = input; //! error
    return 0;
}
