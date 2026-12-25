// N3220 6.2.1 and 6.7.1. The outer block cannot redeclare the parameter.
#include "state.h"
State *keep(State *input)
{
    State *none = 0;
    int input = 1; //! error:9
    return none;
}
