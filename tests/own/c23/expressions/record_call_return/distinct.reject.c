// N3096 6.2.7 and 6.8.6.4. The two layouts match but their tags differ.
#include "api.h"
struct Point { int x; int y; };
struct Point bad(int n) {
    return make_pair(n);
}
//! error@5:12
