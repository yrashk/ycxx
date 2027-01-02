// [dcl.init.aggr]. The designated child has no conversion from Other.
#include "pair.h"
struct Other { int x; int y; };
Other wrong = { 7, 9 };
int bad()
{
    Frame frame = { .second = wrong }; //! error
    return frame.second.x;
}
