// N3096 6.5.1 and 6.5.15. Lookup also applies to the unselected operand.
#include "api.h"
unsigned long bad(void) {
    return 1 ? Won : Missing; //! error:22
}
