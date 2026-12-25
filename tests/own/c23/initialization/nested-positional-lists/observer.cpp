extern "C" {
#include "inspect.h"
int cleared(void);
}
int main() {
    if (filled()) return 1;
    if (partial()) return 2;
    if (cleared()) return 3;
    return filled() || cleared();
}
