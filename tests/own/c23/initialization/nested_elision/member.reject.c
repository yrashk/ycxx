// N3096 6.7.10. A designation in the outer brace list must start in Frame.
#include "api.h"
int bad(void) {
    return check_local(&(struct Frame){3, 5, .right = 7}); //! error:47
}
