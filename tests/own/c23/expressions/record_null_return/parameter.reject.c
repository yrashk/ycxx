// N3096 6.3.2.3p3. An integer parameter is not an integer constant expression.
#include "api.h"
BadgeRef bad(int value) {
    return value; //! error:12
}
