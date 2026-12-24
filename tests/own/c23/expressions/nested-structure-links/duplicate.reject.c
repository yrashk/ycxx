// N3220 6.2.1 and 6.7.1. Both declarations occupy the same inner scope.
#include "node.h"
int check(struct Node *start) {
    {
        Node *p = start;
        struct Node *p = start; //! error:22
        return p == 0;
    }
}
