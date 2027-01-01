extern "C" {
#include "api.h"
}

int main()
{
    if (sequence(4) != 756 || sequence(-2) != 90) return 1;
    if (branch(0) != 0 || branch(258) != 266 || branch(-1) != 260) return 2;
    if (omitted(11) != 12 || omitted(-13) != -12) return 3;
    return 0;
}
