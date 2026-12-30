// [conv.array] and [dcl.init]. A Bucket pointer cannot initialize a Slot pointer.
#include "api.h"
int bad() {
    Bin rows[] = {{17, 19}};
    Entry *view = rows; //! error
    return view->count;
}
