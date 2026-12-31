// N3096 6.5.2.3, 6.5.16.1, 6.7.2.1 and 7.21. Direct uses name the promoted leaves.
// PEER: observer.cpp
// EXIT: 0
#include "sample.h"
#include "api.h"

int read_end(const struct Sample *p) { return p->end; }
int read_level(const struct Sample *p) { return p->level; }
int read_code(const struct Sample *p) { return p->code; }
void set_end(struct Sample *p, int value) { p->end = value; }
void set_level(struct Sample *p, int value) { p->level = value; }
void set_code(struct Sample *p, int value) { p->code = value; }

enum { End = __builtin_offsetof(struct Sample, end) };
enum { Level = __builtin_offsetof(struct Sample, level) };
enum { Code = __builtin_offsetof(struct Sample, code) };
enum { Alias = __builtin_offsetof(struct Sample, alias) };

int end_offset(void) { return End; }
int level_offset(void) { return Level; }
int code_offset(void) { return Code; }
int alias_offset(void) { return Alias; }
unsigned long sample_size(void) { return sizeof(struct Sample); }
