// PEER: provider.cpp
// N3096 6.7.6.3. An array typedef parameter adjusts to a pointer to a slot.
typedef int *Pair[2];
int exchange(Pair pair);

int read_pair(int **pair);
int read_pair(Pair pair) {
    *pair[1] += 4;
    return *pair[0];
}

int main(void) {
    int a = 2, b = 9;
    Pair slots = {&a, &b};
    if (exchange(slots) != 9) return 1;
    return slots[0] != &b || slots[1] != &a || a != 6;
}
