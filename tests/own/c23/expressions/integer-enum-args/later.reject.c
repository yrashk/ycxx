// N3096 6.2.1 and 6.7.2.2. The enumerator is declared after the call.
#include "api.h"
void bad(void) {
    reserve_bytes(sizeof(int) * Future); //! error:33
}
enum { Future = 3 };
