// N3096 6.2.1 and 6.7.10. The initializer cannot see a later enumerator.
#include "api.h"
int bad(void) {
    Result status = Pending; //! error:21
    return 0;
}
enum { Pending = 5 };
