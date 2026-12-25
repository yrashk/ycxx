// N3096 6.3.2.1p2, 6.3.2.3p3-5, 6.5.2.3p4, 6.5.9p2-6 and 6.5.14p4.
// PEER: observer.cpp
#include "hooks.h"

int incomplete(View hooks) {
    if (hooks == 0 || hooks->start == (HandlerAlias)0 || hooks->finish == (Cleanup)0)
        return 13;
    return 19;
}

int has_start(const Hooks *hooks) { return (Handler)0 != hooks->start; }
int no_start(const struct Registry *hooks) { return hooks->start == nullptr; }
int has_finish(View hooks) { return hooks->finish != 0; }
int no_finish(Hooks *const hooks) { return nullptr == hooks->finish; }
