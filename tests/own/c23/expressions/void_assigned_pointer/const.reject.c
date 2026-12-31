// N3096 6.5.2.2 and 6.5.16.1. Converting to void * would discard const.
#include "api.h"
void bad(int index) {
    const struct Parcel *item;
    item = fetch(index);
    release(item); //! error:13
}
