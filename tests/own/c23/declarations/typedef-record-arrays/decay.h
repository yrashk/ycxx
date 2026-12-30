#include "api.h"

int main(void) {
    Entry fixed[2] = {{5, 7}, {11, 13}};
    struct Slot *first = fixed;
    const Slot *view = fixed;
    if (first != &fixed[0] || view != first) return 1;
    first->code = 31;
    if (view->code != 31 || fixed[0].code != 31 || fixed[1].code != 11) return 2;

    Bin inferred[] = {{17, 19}, {23, 29}};
    Bucket *base = inferred;
    const Bin *reader = inferred;
    if (base != &inferred[0] || reader != base) return 3;
    base[1].count = 37;
    if (reader[1].count != 37 || inferred[1].count != 37) return 4;
    return inferred[0].count != 19;
}
