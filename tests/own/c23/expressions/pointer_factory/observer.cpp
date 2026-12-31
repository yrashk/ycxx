extern "C" {
#include "api.h"
}

static Sample first{13, 23};
static Sample second{13, 23};
static Sample *available;
static int creates;
static int queries;
static int last;
static bool failed;

extern "C" void *create(unsigned long bytes) {
    ++creates;
    if (bytes != sizeof(Sample)) failed = true;
    return available;
}

extern "C" Sample *lookup(int key) {
    ++queries;
    last = key;
    return key == 47 ? &second : nullptr;
}

int main() {
    available = &first;
    if (explicit_result() != &first || creates != 1) return 1;
    available = &second;
    if (implicit_result() != &second || creates != 2) return 2;
    available = nullptr;
    if (explicit_result() != nullptr || creates != 3) return 3;
    if (implicit_result() != nullptr || creates != 4) return 4;
    if (typed_result(47) != &second || queries != 1 || last != 47) return 5;
    if (typed_result(-5) != nullptr || queries != 2 || last != -5) return 6;
    return failed || creates != 4;
}
