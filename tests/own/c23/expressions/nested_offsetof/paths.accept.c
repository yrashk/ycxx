// N3096 6.6 and 7.21, DR 496. Padding and promoted fields contribute once.
#include "packet.h"
static_assert(__builtin_offsetof(Packet, site.grid.count) ==
              __builtin_offsetof(Packet, site) + __builtin_offsetof(struct Site, grid) +
              __builtin_offsetof(struct Grid, count));
static_assert(__builtin_offsetof(Packet, site.count) ==
              __builtin_offsetof(Packet, site) + __builtin_offsetof(struct Site, count));
static_assert(__builtin_offsetof(Packet, payload.code) == __builtin_offsetof(Packet, payload.raw));
