extern "C" {
#include "api.h"
}

static int calls;
static int last;

extern "C" Outcome classify(int code) {
    ++calls;
    last = code;
    return code < 0 ? Retry : Accepted;
}

int main() {
    Report report{11, Pending, 13};
    if (forward(-7) != Retry || calls != 1 || last != -7) return 1;
    if (forward(19) != Accepted || calls != 2 || last != 19) return 2;
    if (initialize(-23) != -17 || calls != 3 || last != -23) return 3;
    if (initialize(29) != 31 || calls != 4 || last != 29) return 4;
    save(&report, -37);
    if (report.status != Retry || calls != 5 || last != -37) return 5;
    save(&report, 41);
    if (report.status != Accepted || calls != 6 || last != 41) return 6;
    return report.tag != 11 || report.guard != 13;
}
