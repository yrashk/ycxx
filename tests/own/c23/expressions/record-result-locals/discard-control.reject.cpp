// [conv.qual] and [stmt.return]. The local still points to a const object.
#include "state.h"
State *edit(const State *input)
{
    const State *view = input;
    return view; //! error
}
