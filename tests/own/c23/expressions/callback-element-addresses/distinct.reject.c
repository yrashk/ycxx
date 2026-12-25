// N3220 6.2.7 and 6.5.3.3. The second pointer has a different target type.
#include "row.h"
struct Other { int key; int id; };
int bad(struct Policy *policy, struct Row *p, struct Other *q) {
    return policy->check(&p[1], &q[0]); //! error:33
}
