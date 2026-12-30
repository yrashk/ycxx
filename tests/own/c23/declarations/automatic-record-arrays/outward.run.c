// N3096 6.2.4, 6.5.3.4, 6.7.6.2, 6.7.8, 6.7.10 and 6.8.6.1.
// Both paths leave the arrays behind and retain the outer object's address and value.
// EXIT: 0
#include "api.h"

static int collect(int index) {
    int total = 5;
    int *saved = &total;
    {
        Entry rows[] = {{7, -11}, {13, 17}};
        Entry work[2];
        if (sizeof rows != 2 * sizeof(Entry) || sizeof work != sizeof rows) return -1;
        work[index] = rows[index];
        total += work[index].key;
        if (work[index].count < 0) goto done;
        total += work[index].count;
    }
    total += 100;
done:
    if (saved != &total) return -2;
    return *saved;
}

int main(void) {
    if (collect(0) != 12) return 1;
    if (collect(1) != 135) return 2;
    return collect(0) != 12;
}
