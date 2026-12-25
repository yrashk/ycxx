// [expr.ref] and [expr.ass]. The parameter object is const inside the definition.
#include "api.h"
int push(Event *original, const Entry item) {
    item.change = 1; //! error
    return original->time;
}
