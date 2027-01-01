// N3096 6.5.2.1, 6.5.2.4 and 6.5.16.1. Only the old index selects the destination.
// EXIT: 0
int first(int n) { return n + 23; }
int second(int n) { return n - 11; }

int main(void) {
    int (*local[2])(int) = {first, first};
    int i = 0;
    local[i++] = second;
    if (i != 1) return 1;
    if (local[1](11) != 34) return 2;
    return local[0](11);
}
