// [class.mem], [class.union] and [support.types.layout]. Use named subobjects.
// PEER: observer.cpp
// EXIT: 0
#include "layout.h"
extern "C" {
#include "api.h"

int grid_count(void) {
    return __builtin_offsetof(Header, site) + __builtin_offsetof(Site, grid)
           + __builtin_offsetof(Grid, count);
}
int site_count(void) {
    return __builtin_offsetof(Header, site) + __builtin_offsetof(Site, reading)
           + __builtin_offsetof(Reading, count);
}
int detail_count(void) {
    return __builtin_offsetof(Header, details) + __builtin_offsetof(Details, count);
}
int payload_code(void) {
    return __builtin_offsetof(Header, payload) + __builtin_offsetof(Payload, code);
}
int payload_raw(void) {
    return __builtin_offsetof(Header, payload) + __builtin_offsetof(Payload, raw);
}
}
