// N3096 6.6, 6.7.2.1 and 7.21. Direct offsets are integer constant expressions.
#include "api.h"

static_assert(__builtin_offsetof(struct Packet, kind) == 0);
static_assert(__builtin_offsetof(Frame, sequence) == 8);
static_assert(__builtin_offsetof(struct Packet, flags) == 16);
static_assert(__builtin_offsetof(union Payload, number) == 0);
static_assert(__builtin_offsetof(Data, ticks) == 0);
static_assert(__builtin_offsetof(Frame, kind) - 1 > 0);

void direct(int a[__builtin_offsetof(struct Packet, sequence)]);
void grouped(int a[(__builtin_offsetof(Frame, sequence))]);
