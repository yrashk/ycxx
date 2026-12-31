// N3096 6.7.10. The second initializer has no corresponding element.
// FLAGS: -pedantic-errors
#include "api.h"
void build(void) {
    static struct Row rows[1] = {
        {1, "one"},
        {2, "two"} //! error:9
    };
}
