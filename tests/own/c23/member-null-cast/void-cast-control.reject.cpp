// [conv.ptr] and [expr.assign]. A null void pointer cannot implicitly convert to char * in C++.
#include "message.h"

void clear_workspace(MessageRef message) {
    message->workspace = ((void *)0); //! error
}
