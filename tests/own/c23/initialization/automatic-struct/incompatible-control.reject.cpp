// [dcl.init.aggr]. The callback has a different first parameter type.
#include "meter.h"
struct Other;
int wrong(struct Other *m, int input);
int bad() {
    Meter meter = {wrong, 17, 3U}; //! error
    return inspect(&meter, 1);
}
