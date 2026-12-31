// [conv.func] and [stmt.return]. An extra parameter changes the function type.
extern "C" {
#include "api.h"
int combine(int, int);
Operation bad() {
    return combine; //! error
}
}
