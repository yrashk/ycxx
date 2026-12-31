// N3096 6.2.7 and 6.7.6.3. Distinct enumeration types in the two prototypes.
#include "api.h"
typedef enum { Left = -23, Right = 17 } Turn;
int steer(Direction);
int steer(Turn value) { //! error:5
    return value;
}
