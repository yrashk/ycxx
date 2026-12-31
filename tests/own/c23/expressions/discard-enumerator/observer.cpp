extern "C" {
#include "api.h"
}

static int values[7];
static int calls;

extern "C" void record(int value) {
    if (calls < 7) values[calls] = value;
    ++calls;
}

int main() {
    check_limit(4);
    check_limit(5);
    if (calls != 2 || values[0] != 17 || values[1] != 23) return 1;
    check_local(7, 9);
    check_local(3, 2);
    if (calls != 4 || values[2] != 31 || values[3] != 37) return 2;
    walk(8);
    return calls != 7 || values[4] != 0 || values[5] != 3 || values[6] != 6;
}
