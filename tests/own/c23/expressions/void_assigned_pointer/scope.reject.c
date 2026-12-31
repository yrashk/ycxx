// N3096 6.2.1. The assigned local is out of scope at the call.
#include "api.h"
void bad(int index) {
    {
        struct Parcel *item;
        item = fetch(index);
    }
    release(item); //! error:13
}
