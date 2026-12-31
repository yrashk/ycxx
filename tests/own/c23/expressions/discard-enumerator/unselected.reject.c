// N3096 6.5.1 and 6.5.15. The discarded branch must still be well-formed.
#include "api.h"
void bad(void) {
    1 ? record(Limit) : record(Missing); //! error:32
}
