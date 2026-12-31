// N3096 6.6 and 6.7.10. An automatic array still requires constant indices.
#include "api.h"
void bad(int n) {
    struct Entry rows[2] = {
        [n] = {17} //! error:10
    };
}
