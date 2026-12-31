// N3096 6.5.2.1, 6.6 and 7.21. Include tail padding between successive records.
#include "shelf.h"
static_assert(__builtin_offsetof(Rack, labels[0]) == __builtin_offsetof(Rack, labels));
static_assert(__builtin_offsetof(Rack, ticks[2].grade) ==
              __builtin_offsetof(Rack, ticks[1].grade) + sizeof(struct Tick));
static_assert(__builtin_offsetof(Rack, weights[1][0]) ==
              __builtin_offsetof(Rack, weights[0][2]) + sizeof(int));
