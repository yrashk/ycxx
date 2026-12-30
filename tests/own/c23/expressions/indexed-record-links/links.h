#include "api.h"

static struct Chain published = {};

int check_links(void) {
    struct Chain working = {};
    struct Node root = {};
    if (working.entries[0].next != 0 || 0 != working.entries[1].next) return 1;
    if (published.entries[2].next != 0 || 0 != published.entries[0].previous) return 2;
    if (connect_nodes(&working, &root)) return 3;

    int i = 0;
    if (working.entries[i++].next == 0) return 4;
    if (i != 1 || 0 == working.entries[i].previous) return 5;
    if (working.entries[i].next != 0 || &root != working.entries[i].previous) return 6;
    return working.entries[0].next != &root;
}
