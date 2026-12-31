// N3096 6.6 and 6.7.10. A parameter value is not a constant expression.
#include "api.h"
void build(int n) {
    static struct Row rows[2] = {
        {n, "leaf"} //! error:10
    };
}
