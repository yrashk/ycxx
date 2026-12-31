// N3096 6.2.1 and 6.5.2.2. The inner int hides the assigned pointer.
#include "api.h"
void bad(int index) {
    struct Parcel *item;
    item = fetch(index);
    {
        int item = 7;
        release(item); //! error:17
    }
}
