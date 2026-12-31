// N3096 6.2.1 and 6.7p3. An outer block declaration cannot redeclare a parameter.
#include "api.h"
int bad(Direction direction) {
    int direction = 0; //! error:9
    return 0;
}
