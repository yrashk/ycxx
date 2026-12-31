extern "C" {
#include "api.h"
}

static const Block *expected;
static int calls;

extern "C" unsigned long observe(const Block *p, unsigned long bytes) {
    ++calls;
    return p == expected ? bytes : 0;
}

int main() {
    Block blocks[] = {{7, {19}, 31}, {8, {29}, 43}};
    expected = blocks;
    unsigned long bytes = sizeof blocks[0].words;
    if (measure(blocks) != bytes || grouped(blocks) != bytes)
        return 1;
    expected = nullptr;
    if (measure(nullptr) != bytes || grouped(nullptr) != bytes || calls != 4)
        return 2;
    Block *cursor = blocks;
    int *words = cursor++->words;
    if (cursor != blocks + 1 || words != blocks[0].words)
        return 3;
    return *words != 19 || cursor->words[0] != 29 || blocks[0].guard != 31;
}
