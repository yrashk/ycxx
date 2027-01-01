// N3096 6.2.1 and 6.7.10. The local index hides the valid outer index.
#include "api.h"
enum { I = 1 };
int outside(void)
{
    enum { I = 3 };
    struct Row row = {.a = {[I] = 7}}; //! error:30
    return inspect(&row);
}
