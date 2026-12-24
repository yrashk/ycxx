// [expr.sub] and [conv.qual]. Taking the address preserves const.
#include "record.h"
int check(const Entry *p) {
    Entry *slot = &p[1]; //! error
    return slot == p;
}
