// [dcl.link] and [expr.eq]. Each field changes independently and neither function should run.
extern "C" {
#include "hooks.h"
int incomplete(View);
int has_start(View);
int no_start(View);
int has_finish(View);
int no_finish(Hooks *);
}

static int called;
extern "C" int start(int value) { ++called; return value; }
extern "C" void finish(void *) { ++called; }

int main() {
    Hooks neither{1, nullptr, nullptr};
    Hooks first{2, start, nullptr};
    Hooks second{3, nullptr, finish};
    Hooks both{4, start, finish};
    if (incomplete(nullptr) != 13 || incomplete(&neither) != 13) return 1;
    if (incomplete(&first) != 13 || incomplete(&second) != 13 || incomplete(&both) != 19) return 2;
    if (has_start(&first) != 1 || has_start(&second) != 0) return 3;
    if (no_start(&first) != 0 || no_start(&second) != 1) return 4;
    if (has_finish(&first) != 0 || has_finish(&second) != 1) return 5;
    if (no_finish(&first) != 1 || no_finish(&second) != 0) return 6;
    return called != 0;
}
