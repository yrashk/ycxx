// N3096 6.2.3, 6.5.3.4 and 6.7.2.3. Record type names include tags and aliases.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

unsigned long strip_alignment(void) { return alignof(struct Strip); }
unsigned long band_alignment(void) { return _Alignof(const Band); }
unsigned long overlay_alignment(void) { return _Alignof(union Overlay); }
unsigned long data_alignment(void) { return alignof(Data); }
