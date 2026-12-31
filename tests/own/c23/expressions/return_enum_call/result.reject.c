// N3096 6.5.16.1 and 6.8.6.4p3. A pointer cannot supply the enum return value.
#include "api.h"
int *lookup(int);
Receipt bad(int key) {
    return lookup(key); //! error:12
}
