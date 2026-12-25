// N3096 6.3.2.3p3 and 6.5.16.1p1. Even on the zero path a parameter is not a constant expression.
#include "message.h"

int clear_workspace(MessageRef message, int value) {
    if (value != 0) return 1;
    message->workspace = value; //! error
    return 0;
}
