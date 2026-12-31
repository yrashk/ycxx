extern "C" {
#include "api.h"
}

static Plan first{3, -7};
static Plan second{2, 0};
static int lookups;
static int visits;
static bool failed;

extern "C" Plan *lookup(int key) {
    ++lookups;
    return key == 1 ? &first : &second;
}

extern "C" void visit(int index) {
    if (index != visits) failed = true;
    ++visits;
}

int main() {
    if (run_plan(1) != 31 || lookups != 1 || visits != 3 || failed) return 1;
    if (run_plan(2) != 47 || lookups != 2 || visits != 3) return 2;
    visits = 0;
    first.limit = 0;
    if (run_plan(1) != 31 || lookups != 3 || visits != 1 || failed) return 3;
    return plan_limit(2) != 2 || lookups != 4;
}
