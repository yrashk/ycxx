// N3096 6.3.2.3p3. A nonzero literal cannot act as a null pointer constant.
#include "api.h"
Key *bad(void) {
    return 1; //! error:12
}
