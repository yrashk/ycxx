#include "api.h"

int sample(void) {
    static struct Item items[] = {
        {41, "up"},
        {19},
        {-8, "in"},
    };
    return examine(items, sizeof items);
}
