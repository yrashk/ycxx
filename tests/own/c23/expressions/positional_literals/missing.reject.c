// N3096 6.7.10. An empty scalar initializer requires braces.
#include "api.h"
int bad(void) {
    return (struct Point){1, , 3}.z; //! error:30
}
