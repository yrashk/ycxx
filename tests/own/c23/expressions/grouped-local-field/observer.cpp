extern "C" {
#include "api.h"
}

static const Badge *outer;
static int calls;
static bool failed;

extern "C" void inspect(const Badge *current, int step) {
    if (++calls != step || !current) {
        failed = true;
        return;
    }
    if (step == 1) outer = current;
    if (step == 2) {
        if (current == outer || current->serial != 0 || current->flags != 59) failed = true;
    } else {
        if (current != outer || current->serial != -31 || current->flags != 0) failed = true;
    }
    if (step == 3) outer = nullptr;
}

int main() {
    if (check_local(-31) != -31) return 1;
    return failed || calls != 3;
}
