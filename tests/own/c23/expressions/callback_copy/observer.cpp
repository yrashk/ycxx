extern "C" {
#include "api.h"
}

static int calls;

extern "C" int increment(int n) {
    ++calls;
    return n + 11;
}

extern "C" int decrement(int n) {
    ++calls;
    return n - 7;
}

int main() {
    const Source active{increment, 41};
    const Source empty{nullptr, 53};
    Receiver first{67, decrement, decrement};
    Receiver second{79, increment, nullptr};

    copy_from(&first, &active);
    if (first.target != increment || calls != 0) return 1;
    if (invoke(&first, 15) != 26 || calls != 1) return 2;
    copy_slot(&first, &first);
    if (first.target != increment || calls != 1) return 3;
    copy_slot(&second, &first);
    if (second.target != increment || calls != 1) return 4;
    copy_from(&first, &empty);
    if (first.target != nullptr || empty.target != nullptr) return 5;
    if (invoke(&second, -8) != 3 || calls != 2) return 6;
    copy_slot(&second, &first);
    if (second.target != nullptr || calls != 2) return 7;
    if (active.target != increment || active.serial != 41 || empty.serial != 53) return 8;
    if (first.marker != 67 || first.backup != decrement) return 9;
    return second.marker != 79 || second.backup != increment;
}
