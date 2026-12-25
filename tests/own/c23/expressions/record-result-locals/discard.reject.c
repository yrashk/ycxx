// N3220 6.5.17.2 and 6.8.7.5. Reading the pointer does not remove pointee const.
#include "state.h"
State *edit(const State *input)
{
    const State *view = input;
    return view; //! error:12
}
