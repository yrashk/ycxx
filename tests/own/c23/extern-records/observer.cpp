extern "C" {
#include "entry.h"
extern int first;
extern int second;
}

int main() {
    if (entry.id != -9 || entry.link != &second) return 1;
    if (*entry.link != 31 || first != 17) return 2;
    *entry.link = 43;
    return second != 43 || first != 17;
}
