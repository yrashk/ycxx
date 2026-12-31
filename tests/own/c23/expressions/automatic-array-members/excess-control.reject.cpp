// [dcl.init.aggr]. Only four elements fit inside the inner braces.
#include "api.h"
int excess()
{
    Batch result = {11, {1, 2, 3, 5, 7}, 17}; //! error
    return inspect_batch(&result);
}
