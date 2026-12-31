// [dcl.init]. No conversion connects the two unrelated classes.
extern "C" {
#include "api.h"
}
struct Other { int first; int second; };
int bad(int n) {
    Other value = make_pair(n); //! error
    return value.first;
}
