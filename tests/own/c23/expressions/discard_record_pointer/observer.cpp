extern "C" {
#include "api.h"
}

struct Ticket { int code; };
static int calls;
static int last;

extern "C" void record(int value) {
    ++calls;
    last = value;
}

int main() {
    Entry entry{11};
    const Entry view{13};
    Ticket ticket{19};
    ignore(&entry, &ticket, &view);
    if (calls != 1 || last != 17) return 1;
    if (shadow(&ticket, -29) != -29 || calls != 2 || last != 23) return 2;
    ignore(nullptr, nullptr, nullptr);
    if (calls != 3 || last != 17) return 3;
    if (shadow(nullptr, 31) != 31 || calls != 4 || last != 23) return 4;
    return entry.value != 11 || view.value != 13 || ticket.code != 19;
}
