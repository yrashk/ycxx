// N3096 6.2.1 and 6.7.10. The inner name already denotes the structure in its initializer.
#include "api.h"
int bad(int x) {
    {
        struct Frozen x = {x, {}, -921}; //! error:28
    }
    return 0;
}
