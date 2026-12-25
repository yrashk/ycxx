// N3220 6.3.2.3, 6.5.3.3 and 6.5.17.2. A Node ** cannot be passed as const Node **.
#include "links.h"
int publish(const Entry **slot);
int bad(Entry *node) {
    return publish(&node->left); //! error:20
}
