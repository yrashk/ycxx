// N3096 6.5.2.2p1. Completing the result after the call is too late.
#include "api.h"
struct Future;
struct Future build(int);
int bad(int n) {
    struct Pair value = build(n);
    return value.first;
}
struct Future { int first; int second; };
//! error@6:25
