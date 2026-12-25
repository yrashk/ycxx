#include "inspect.h"
int main(void) {
    if (filled()) return 1;
    if (partial()) return 2;
    return filled() || partial();
}
