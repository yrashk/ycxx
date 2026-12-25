// [expr.ref]. The alias is not a member of Sample.
#include "sample.h"
int lookup(const Sample *p, int i) {
    int value = p[i].Key; //! error
    return value;
}
