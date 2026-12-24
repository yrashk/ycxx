// [basic.scope.block]. The spelling of the type cannot create a second local with the same name.
#include "node.h"
int check(struct Node *start) {
    {
        Node *p = start;
        struct Node *p = start; //! error:22
        return p == 0;
    }
}
