// N3096 6.5.2.4. The pointer itself must be modifiable.
#include "api.h"
unsigned long bad(struct Block *const p) {
    return sizeof(p++->words); //! error:20
}
