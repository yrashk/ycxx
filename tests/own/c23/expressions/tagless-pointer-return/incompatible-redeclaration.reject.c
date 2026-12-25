#include "types.h"

typedef struct { int payload; } SeparateCargo;
typedef SeparateCargo *SeparateRef;

Cargo *select_result(CargoRef first, SeparateRef second);
SeparateRef select_result(CargoRef first, SeparateRef second)  //! error@+0:13
{
    return second;
}
