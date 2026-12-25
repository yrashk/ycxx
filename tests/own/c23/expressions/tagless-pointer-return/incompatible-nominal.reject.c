#include "types.h"

typedef struct { int payload; } SeparateCargo;
typedef SeparateCargo *SeparateRef;

CargoRef return_wrong_record(CargoRef first, SeparateRef second)
{
    return second;  //! error@+0:12
}
