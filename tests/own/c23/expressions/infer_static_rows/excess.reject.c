// N3096 6.7.10. Inferring the outer bound cannot extend a row.
// FLAGS: -pedantic-errors
#include "api.h"
void build(void) {
    static struct Item items[] = {
        {9, "out", 4} //! error:20
    };
}
