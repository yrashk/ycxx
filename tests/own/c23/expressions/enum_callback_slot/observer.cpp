extern "C" {
#include "api.h"
}

struct Context { int calls; int total; };

static const int input = 31;
static Context state{0, 0};

extern "C" int add(const void *source, int n, void *context) {
    if (source != &input || context != &state) return -1;
    Context *counter = static_cast<Context *>(context);
    ++counter->calls;
    counter->total += *static_cast<const int *>(source) + n;
    return counter->total;
}

extern "C" int subtract(const void *source, int n, void *context) {
    return add(source, -n, context);
}

int main() {
    Filter filter{11, nullptr, 13};
    if (install(&filter, add) != Installed || filter.action != add || state.calls) return 1;
    if (filter.action(&input, 7, &state) != 38 || state.calls != 1) return 2;
    if (install(&filter, subtract) != Installed || filter.action != subtract) return 3;
    if (filter.action(&input, 19, &state) != 50 || state.calls != 2) return 4;
    if (install(&filter, nullptr) != Installed || filter.action != nullptr) return 5;
    return filter.before != 11 || filter.after != 13 || state.calls != 2;
}
