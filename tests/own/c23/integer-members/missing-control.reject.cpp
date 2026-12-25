// [expr.ref]. The same selection is ill-formed in C++.
#include "entry.h"
int compare(const struct Entry *p) {
    return p->other < 0; //! error
}
