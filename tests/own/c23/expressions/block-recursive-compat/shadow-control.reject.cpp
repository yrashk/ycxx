// [conv.ptr]. The local class remains distinct from the outer class.
#include "api.h"
int bad(Node *source)
{
    struct Node { Node *next; int key; };
    Node *local = source; //! error
    return local->key;
}
