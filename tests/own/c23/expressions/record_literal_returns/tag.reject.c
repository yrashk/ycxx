// N3096 6.5.16.1 and 6.8.6.4. The result requires the declared tag.
#include "api.h"
struct Other { int start; int end; };
struct Interval bad(int n) {
    return (struct Other){n, 13}; //! error:12
}
