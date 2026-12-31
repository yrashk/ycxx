// N3096 6.5.3.2p3 and 6.8.6.4. Taking the address preserves the element's const.
#include "api.h"
int *bad(struct View *p) {
    return &p->words[1]; //! error:12
}
