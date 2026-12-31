// [conv.ptr]. Only an integer literal of value zero can supply this null pointer.
#include "api.h"
void bad(Slot *p) {
    p->action = 1; //! error
}
