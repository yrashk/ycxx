// [conv.qual]. The nested pointer cannot discard const on its target.
#include "view.h"
int invalid(Parent *p) {
    return change(p->payload.edges.first); //! error
}
