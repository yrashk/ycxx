// [expr.sizeof], [expr.alignof] and [support.types.layout].
// PEER: observer.cpp
// EXIT: 0
#include "prefix.h"

extern "C" {
#include "api.h"

int payload_offset(void) { return __builtin_offsetof(NoteWithByte, payload); }
unsigned long note_size(void) { return sizeof(NotePrefix); }
unsigned long note_alignment(void) { return alignof(NotePrefix); }
int rows_offset(void) { return __builtin_offsetof(PageWithRow, rows); }
unsigned long page_size(void) { return sizeof(PagePrefix); }
unsigned long page_alignment(void) { return alignof(PagePrefix); }
}
