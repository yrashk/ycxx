// [class.union.anon], [expr.ref] and [support.types.layout].
// PEER: observer.cpp
// EXIT: 0
#include "control.h"
extern "C" {
#include "api.h"

int read_end(const Sample *p) { return p->span.end; }
int read_level(const Sample *p) { return p->reading.level; }
int read_code(const Sample *p) { return p->code; }
void set_end(Sample *p, int value) { p->span.end = value; }
void set_level(Sample *p, int value) { p->reading.level = value; }
void set_code(Sample *p, int value) { p->code = value; }

int end_offset(void) {
    return __builtin_offsetof(Sample, span) + __builtin_offsetof(Span, end);
}
int level_offset(void) { return __builtin_offsetof(Sample, reading); }
int code_offset(void) { return __builtin_offsetof(Sample, code); }
int alias_offset(void) { return __builtin_offsetof(Sample, alias); }
unsigned long sample_size(void) { return sizeof(Sample); }
}
