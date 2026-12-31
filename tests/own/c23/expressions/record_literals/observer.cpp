extern "C" {
#include "api.h"
}

static int calls;
static Pair *outer_left;
static Pair *outer_right;

static bool cleared(const Pair *p) {
    return p && p->first == 0 && p->last == 0;
}

extern "C" int inspect(Pair *left, Pair *right) {
    ++calls;
    if (left == right || !cleared(left) || !cleared(right))
        return 1;
    if (calls == 2) {
        if (left == outer_left || left == outer_right ||
            right == outer_left || right == outer_right)
            return 2;
        left->first = -13;
        right->last = -29;
        return 0;
    }
    if (calls != 1)
        return 3;
    outer_left = left;
    outer_right = right;
    left->first = 31;
    right->last = 47;
    int result = descend();
    outer_left = nullptr;
    outer_right = nullptr;
    if (left->first != 31 || left->last != 0 || right->first != 0 || right->last != 47)
        return 4;
    return result;
}

static int visits;
static Pair *saved;
static bool failed;

extern "C" void mark(Pair *value) {
    ++visits;
    if (!cleared(value)) {
        failed = true;
        return;
    }
    if (visits == 1) {
        saved = value;
        value->first = 59;
        value->last = 67;
    } else {
        if (value != saved)
            failed = true;
        saved = nullptr;
    }
}

int main() {
    if (read_last() != 0)
        return 5;
    int result = descend();
    if (result)
        return result;
    if (calls != 2)
        return 6;
    if (revisit(2) != 0 || visits != 2 || failed)
        return 7;
    return 0;
}
