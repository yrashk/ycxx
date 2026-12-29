// N3096 6.5.2.2 and 6.5.16.1. A nonzero size cannot supply the context pointer.
#include "dispatch.h"
int misplaced(unsigned long width) {
    return deliver(sizeof(Sample), width, 7UL); //! error:20
}
