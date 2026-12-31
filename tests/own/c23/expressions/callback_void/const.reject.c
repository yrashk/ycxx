// N3096 6.5.2.2p2 and 6.5.16.1. Conversion to void * cannot drop const.
#include "api.h"
void bad(Proc cb, void *ctx, const struct Record *record) {
    cb(ctx, record); //! error:13
}
