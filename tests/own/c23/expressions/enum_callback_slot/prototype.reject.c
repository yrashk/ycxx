// N3096 6.2.7 and 6.7.6.3. The definition changes the callback arity.
#include "api.h"
typedef int (*ShortHook)(const void *, int);
Result install(struct Filter *filter, ShortHook callback) { //! error:8
    return Refused;
}
