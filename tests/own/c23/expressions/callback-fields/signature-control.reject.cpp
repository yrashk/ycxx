// [dcl.init.aggr] and [conv.func]. The function takes two arguments.
#include "api.h"
int combine(int, int);
void setup()
{
    Action bad{3, combine, 5}; //! error
}
