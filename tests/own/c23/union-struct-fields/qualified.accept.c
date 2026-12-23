// N3220 6.7.3.2 and 6.7.4.1. Slot supplies alignment while bytes supplies the largest extent.
#include "shape.h"
typedef union {
    const struct Slot direct;
    volatile Slot alias;
    unsigned char bytes[17];
    short align;
} Bucket;
