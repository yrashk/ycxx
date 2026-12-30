// [dcl.init] and [dcl.enum]. Copy-initialization cannot implicitly convert int to Status.
#include "api.h"
int bad(int input) {
    Status status = input; //! error
    return 0;
}
