// N3096 6.2.1, 6.5.3.4 and 6.7.10. The inner array is still incomplete.
#include "api.h"
static int items[3];
void build(void) {
    static struct Item items[] = {
        {sizeof items, "size"} //! error:17
    };
}
