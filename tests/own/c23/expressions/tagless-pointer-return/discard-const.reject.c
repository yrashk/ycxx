#include "types.h"

CargoRef return_writable(ConstCargoRef first)
{
    return first;  //! error@+0:12
}
