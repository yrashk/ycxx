extern "C" {
#include "api.h"
}

int main() {
    Pair pair{13, {17, 19}, {23, 29}, 31};
    set_first(&pair, -37);
    if (pair.first.value != -37 || pair.second.value != 29) return 1;
    clear_second(&pair);
    if (pair.first.value != -37 || pair.second.value != 0) return 2;
    if (pair.first.guard != 17 || pair.second.guard != 23) return 3;
    return pair.prefix != 13 || pair.suffix != 31;
}
