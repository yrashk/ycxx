extern "C" {
#include "api.h"
}

int main() {
    Channel first{11, Idle, 23};
    Channel second{13, Idle, 29};
    if (fail_channel(&first) != -19 || first.status != Broken) return 1;
    if (second.status != Idle) return 2;
    if (open_channel(&first) != 37 || first.status != Ready) return 3;
    if (fail_channel(&second) != -19 || second.status != Broken) return 4;
    if (first.status != Ready || first.tag != 11 || first.guard != 23) return 5;
    if (adjusted_status(&first, 7) != -12 || first.status != Broken) return 6;
    if (choose_status(&first, 1) != 37 || first.status != Ready) return 7;
    if (choose_status(&first, 0) != 0 || first.status != Idle) return 8;
    if (first.tag != 11 || first.guard != 23 || second.status != Broken) return 9;
    return second.tag != 13 || second.guard != 29;
}
