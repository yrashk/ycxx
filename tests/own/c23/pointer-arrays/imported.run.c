// PEER: provider.cpp
// N3096 6.3.2.1 and 6.5.2.1. The caller observes both kinds of writes.
int change(int **items);

int main(void) {
    int first = 13;
    int second = 17;
    int *items[3] = {&first, &second};
    if (change(items)) return 1;
    if (second != 29 || first != 13) return 2;
    return items[2] != &first || items[1] != &second;
}
