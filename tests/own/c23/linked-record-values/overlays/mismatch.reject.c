// N3096 6.7.10. The specified child cannot take an unrelated record value.
#include "pair.h"
struct Other { int x; int y; };
struct Other wrong = { 7, 9 };
int bad(void)
{
    struct Frame frame = { .second = wrong };
    return frame.second.x;
}
//! error@7:38
