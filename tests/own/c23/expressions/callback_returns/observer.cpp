extern "C" {
#include "api.h"
}

static int calls;

extern "C" int advance(int n) {
    ++calls;
    return n + 19;
}

extern "C" int retreat(int n) {
    ++calls;
    return n - 31;
}

int main() {
    Operation saved = keep(retreat);
    Operation selected = pick();
    if (saved != retreat || selected != advance || keep(advance) != advance) return 1;
    if (keep(nullptr) != nullptr || zero_result() != nullptr || null_result() != nullptr) return 2;
    if (calls != 0) return 3;
    if (saved(8) != -23 || selected(8) != 27) return 4;
    return calls != 2;
}
