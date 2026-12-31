// N3096 6.2.1, 6.6 and 6.7.10. A hidden enumerator cannot make the first clause constant.
// XFAIL: clang #4808 Clang skips the constant-expression check on an overridden field.
// FLAGS: -pedantic-errors
#include "api.h"
enum { Limit = 43 };
void bad(int Limit) {
    static struct Row rows[1] = {
        {.stop = Limit, .stop = 19} //! error:18
    };
}
