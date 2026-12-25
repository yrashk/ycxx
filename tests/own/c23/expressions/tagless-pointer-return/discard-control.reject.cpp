// [conv.qual] and [stmt.return]. Returning this pointer would drop pointee const.
#include "types.h"

CargoRef writable(ConstCargoRef source)
{
    return source; //! error
}
