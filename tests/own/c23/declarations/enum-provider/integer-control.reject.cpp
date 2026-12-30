// [stmt.return] and [dcl.enum]. An integer does not convert implicitly to an enum.
#include "api.h"
State decode(int value) {
    return value; //! error
}
