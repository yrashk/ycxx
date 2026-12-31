// N3096 6.5.16.1 and 6.7.6.3. The callback cannot require a writable input.
#include "api.h"
typedef int (*Mutable)(void *, int, void *);
Result bad(struct Filter *filter, Mutable callback) {
    filter->action = callback;
    return Refused;
}
//! error[ycxx]@5:22
//! error[gcc]@5:20
//! error[clang]@5:20
