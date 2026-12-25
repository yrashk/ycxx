// [dcl.ptr] and [dcl.typedef]. Pointee and pointer qualifications are independent.
#include "self.h"
static_assert(__is_same(decltype(Node::previous), const Node *const *volatile));
