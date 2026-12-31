// [conv.ptr]. C++ requires an explicit conversion from void * to Sample *.
#include "api.h"
Sample *bad() {
    Sample *p = create(sizeof(Sample)); //! error
    return p;
}
