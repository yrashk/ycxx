// [class.copy.assign]. The assignment operator requires a mutable object.
extern "C" {
#include "api.h"
}
int bad(int n) {
    const Pair value{3, 7};
    value = split(n); //! error
    return value.right;
}
