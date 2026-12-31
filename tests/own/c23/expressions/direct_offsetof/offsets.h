#include "api.h"

enum { Sequence = __builtin_offsetof(struct Packet, sequence) };
enum { Flags = __builtin_offsetof(Frame, flags) };
enum { Ticks = __builtin_offsetof(Data, ticks) };

int sequence_offset(void) { return Sequence; }
int flags_offset(void) { return Flags; }
int ticks_offset(void) { return Ticks; }
