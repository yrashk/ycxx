// N3096 6.3.2.2 and 6.5.2.2p5. A void call cannot supply an integer value.
#include "api.h"
int bad(Proc cb, void *ctx, struct Record *record) {
    return cb(ctx, record); //! error:12
}
