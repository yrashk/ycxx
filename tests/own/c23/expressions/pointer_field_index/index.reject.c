// N3096 6.5.2.1p1. Two pointers cannot form a valid subscript.
#include "api.h"
int bad(struct View *p, int *index) {
    return p->words[index]; //! error:20
}
