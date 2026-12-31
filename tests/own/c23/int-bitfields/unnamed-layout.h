#include "unnamed.h"

enum { BoundaryNext = __builtin_offsetof(struct Boundary, next) };
enum { PaddingNext = __builtin_offsetof(struct Padding, next) };
enum { DividedNext = __builtin_offsetof(struct Divided, next) };

int boundary_offset(void) { return BoundaryNext; }
int padding_offset(void) { return PaddingNext; }
int divided_offset(void) { return DividedNext; }

unsigned long boundary_size(void) { return sizeof(struct Boundary); }
unsigned long padding_size(void) { return sizeof(struct Padding); }
unsigned long divided_size(void) { return sizeof(struct Divided); }
