// [expr.eq], [expr.log.or] and [expr.cast]. The guard short-circuits before member access.
#include "hooks.h"
int incomplete(View hooks) {
    if (hooks == 0 || hooks->start == (HandlerAlias)0 || hooks->finish == (Cleanup)0)
        return 13;
    return 19;
}
int start(int value) { return value; }
void finish(void *) {}
int main() {
    Hooks first{2, start, nullptr};
    Hooks both{4, start, finish};
    if (incomplete(nullptr) != 13 || incomplete(&first) != 13) return 1;
    return incomplete(&both) != 19;
}
