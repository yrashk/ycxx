// N3096 6.2.1, 6.6 and 6.7.10. A parameter hides the enumerator.
#include "api.h"
void build(int First) {
    static struct Label table[] = {
        {First, "no"} //! error:10
    };
}
