extern "C" {
#include "api.h"
}

struct Ticket { int number; };

static unsigned long expected;
static void *available;
static int calls;
static bool failed;

extern "C" void *allocate(unsigned long bytes) {
    ++calls;
    if (bytes != expected)
        failed = true;
    return available;
}

int main() {
    Entry writable = {19, 137};
    Entry readable = {31, 56};
    Ticket ticket = {83};
    expected = sizeof(Entry);
    available = &writable;
    if (make_entry() != &writable || calls != 1)
        return 1;
    available = &readable;
    if (make_view() != &readable || calls != 2)
        return 2;
    available = nullptr;
    if (make_entry() != nullptr || calls != 3)
        return 3;
    if (make_view() != nullptr || calls != 4)
        return 4;
    expected = sizeof(Ticket);
    available = &ticket;
    if (make_ticket(sizeof(Ticket)) != &ticket || calls != 5)
        return 5;
    available = nullptr;
    if (make_ticket(sizeof(Ticket)) != nullptr || calls != 6)
        return 6;
    return failed;
}
