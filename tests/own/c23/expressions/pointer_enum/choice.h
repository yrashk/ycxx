#include "api.h"

unsigned char *pick(unsigned long size, unsigned char *small, unsigned char *large) {
    unsigned char *selected = size <= Limit ? small : large;
    return selected;
}

unsigned char *custom(unsigned long size, unsigned long Limit, unsigned char *small, unsigned char *large) {
    unsigned char *selected = size <= Limit ? small : large;
    return selected;
}
