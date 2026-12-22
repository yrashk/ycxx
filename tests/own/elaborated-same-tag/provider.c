// N3220 6.2.3p1 and 6.7.9p3. The tag and ordinary name are in separate name spaces.
#if defined(__cplusplus) || __STDC_VERSION__ < 202311L
#error This provider requires C23
#endif
#include "pending.h"

int pending_snapshot(struct Pending *p) { return p->value + 1; }
