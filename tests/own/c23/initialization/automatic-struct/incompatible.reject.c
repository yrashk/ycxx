// N3220 6.5.17.2 and 6.7.11. The callback parameter must name the correct record type.
#include "meter.h"
struct Other;
int wrong(struct Other *m, int input);
int bad(void) {
    struct Meter meter = {wrong, 17, 3U}; //! error:27
    return inspect(&meter, 1);
}
