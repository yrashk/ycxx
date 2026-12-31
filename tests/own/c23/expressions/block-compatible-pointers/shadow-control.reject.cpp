// [dcl.init] and [conv.ptr]. The inner class is distinct from the global class.
#include "api.h"
int bad(Pair *source)
{
    struct Pair { int x; int y; };
    const Pair *view = source; //! error
    return view->x;
}
