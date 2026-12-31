extern "C" {
#include "api.h"
}

static int calls;
static Job *seen;
static Status prior;

extern "C" Outcome compute(Job *p) {
    ++calls;
    seen = p;
    prior = p->status;
    return p->key < 0 ? Failed : Done;
}

int main() {
    Job first{-7, Waiting, 11};
    Job second{17, Waiting, 23};
    refresh(&first);
    if (calls != 1 || seen != &first || prior != Waiting || first.status != Failed) return 1;
    if (evaluate(&second) != 41 || calls != 2 || seen != &second) return 2;
    if (prior != Waiting || second.status != Done) return 3;
    second.key = -13;
    if (evaluate(&second) != -29 || calls != 3 || prior != Done) return 4;
    if (second.status != Failed || second.guard != 23) return 5;
    return first.status != Failed || first.guard != 11;
}
