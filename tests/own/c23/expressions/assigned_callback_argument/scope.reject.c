// N3096 6.2.1. The assignment in the inner block cannot extend the name's scope.
#include "api.h"
int bad(Transform cb, int input) {
    {
        int value;
        value = input;
    }
    return cb(value); //! error:15
}
