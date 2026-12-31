// N3096 6.2.1, 6.6 and 6.7.10. The local variable hides the enumerator.
#include "api.h"
void build(void) {
    int Next = 4;
    static int key = Next; //! error:22
}
