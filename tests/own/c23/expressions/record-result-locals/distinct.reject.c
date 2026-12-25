// N3220 6.2.7 and 6.8.7.5. Equal layouts do not make two records compatible.
#include "state.h"
typedef struct { int value; } Other;
State *restore(Other *input)
{
    Other *saved = input;
    return saved; //! error:12
}
