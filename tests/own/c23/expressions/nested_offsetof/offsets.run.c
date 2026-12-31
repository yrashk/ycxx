// N3096 6.5.2.3, 6.6 and 7.21, DR 496. Each step selects its own member namespace.
// PEER: observer.cpp
// EXIT: 0
#include "packet.h"
#include "api.h"

enum { GridCount = __builtin_offsetof(Packet, site.grid.count) };
enum { SiteCount = __builtin_offsetof(struct Header, site.count) };
enum { DetailCount = __builtin_offsetof(Packet, details.count) };
enum { PayloadCode = __builtin_offsetof(struct Header, payload.code) };
enum { PayloadRaw = __builtin_offsetof(Packet, payload.raw) };

int grid_count(void) { return GridCount; }
int site_count(void) { return SiteCount; }
int detail_count(void) { return DetailCount; }
int payload_code(void) { return PayloadCode; }
int payload_raw(void) { return PayloadRaw; }
