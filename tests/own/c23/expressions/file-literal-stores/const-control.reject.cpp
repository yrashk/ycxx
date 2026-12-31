// [expr.ass]. The member reached through the pointer is const.
#include "api.h"
extern const Entry *view;
int bad(int n)
{
    view->value = n; //! error
    return n;
}
