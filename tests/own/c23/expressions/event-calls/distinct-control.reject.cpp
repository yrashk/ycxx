// [expr.call] and [dcl.init]. No conversion joins these unrelated aggregates.
#include "api.h"
struct Other { int time; int delta; };
int check(Entry *source) {
    Other item = {17, -5};
    return receive(source, item); //! error
}
