// [expr.alignof], [class.union] and [dcl.typedef].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

unsigned long strip_alignment(void) { return alignof(struct Strip); }
unsigned long band_alignment(void) { return alignof(const Band); }
unsigned long overlay_alignment(void) { return alignof(union Overlay); }
unsigned long data_alignment(void) { return alignof(Data); }
}
