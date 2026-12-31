// N3096 6.5.1 and 6.5.15. Even the unselected operand must name a declared entity.
#include "api.h"
void bad(short *p) {
    p[1 ? Reserve : Missing] = 31; //! error:21
}
