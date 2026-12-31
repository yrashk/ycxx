#include "api.h"

void check_limit(int n) {
    (void)(n < Limit);
    (void)((n < Limit) ? record(17) : record(23));
}

void check_local(int n, int Limit) {
    (void)((n < Limit) ? record(31) : record(37));
}

void walk(int stop) {
    for (int i = 0; i < stop; i += Step)
        record(i);
}
