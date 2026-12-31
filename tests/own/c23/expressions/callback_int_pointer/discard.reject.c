// N3220 6.5.3.3 and 6.5.17.2. The callback can write to its pointee.
#include "api.h"
int bad(Change change, const int *value) {
    return change(value); //! error:19
}
