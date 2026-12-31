#include "api.h"

int fill(struct Ledger *p, unsigned long input) {
    int a = 0;
    int b = 0;
    a = b = p->first = p->byte = p->half = p->word = p->wide = input;
    return a + b;
}

int clear_fields(struct Ledger *p) {
    p->first = p->byte = p->half = p->word = p->wide = 0;
    return 0;
}
