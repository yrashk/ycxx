// N3096 6.5.16.1 and 6.7.10. A nonzero enumerator is not a null pointer constant.
#include "api.h"
void build(void) {
    static struct Label table[] = {
        {First, Next} //! error:17
    };
}
