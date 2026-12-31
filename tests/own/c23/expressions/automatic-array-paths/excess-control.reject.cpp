// [dcl.init.aggr]. Elision cannot extend the enclosing structure.
#include "api.h"
int excess()
{
    Row row = {0, 0, 0, 83, 89, 97}; //! error
    return inspect(&row);
}
