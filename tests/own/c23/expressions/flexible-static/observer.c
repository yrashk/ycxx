// The five objects have storage for the prefix. Never subscript the flexible array.
#include <stddef.h>
#include "report.h"

extern struct Report pending;
extern struct Report blank;
extern struct Report ordered;
extern struct Report named;
extern struct Report revised;

int main(void)
{
    if (sizeof pending != 8 || alignof(struct Report) != 4 || offsetof(struct Report, data) != 8)
        return 1;
    if (pending.id != 0 || pending.count != 0 || blank.id != 0 || blank.count != 0)
        return 2;
    if (ordered.id != 37 || ordered.count != 61)
        return 3;
    if (named.id != 0 || named.count != 79)
        return 4;
    if (revised.id != 83 || revised.count != 97)
        return 5;
    pending.id = 103;
    return blank.id != 0 || pending.id != 103;
}
