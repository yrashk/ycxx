// [conv.func] and [expr.assign]. Function pointer conversion cannot change a parameter type.
#include "records.h"
int mutable_alloc(unsigned char *bytes, int count, int scale);
int install_callback(SlotRef slot) {
    slot->alloc = mutable_alloc; //! error
    return 0;
}
