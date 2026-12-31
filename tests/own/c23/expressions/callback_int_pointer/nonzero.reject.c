// N3220 6.3.2.3 and 6.5.3.3. Only zero supplies a null pointer here.
#include "api.h"
int bad(Compare cmp, const int *right) {
    return cmp(1, right); //! error:16
}
