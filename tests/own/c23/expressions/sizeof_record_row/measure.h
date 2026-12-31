#include "api.h"

int measure(void) {
    static struct Row rows[] = {
        {2, "top"},
        {5, "middle"},
        {8, "bottom"}
    };
    int i = 1;
    unsigned long first = sizeof rows[0];
    unsigned long indexed = sizeof(rows[i++]);
    return report(sizeof rows, first, indexed, i);
}
