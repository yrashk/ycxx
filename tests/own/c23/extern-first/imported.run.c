// PEER: provider.cpp
// N3096 6.2.2. Only the block declares the imported objects in this unit.
int observe(void);

int main(void) {
    extern int total, *source;
    static int *saved = &total;
    if (source != saved || *saved != 5) return 1;
    *source = 21;
    if (observe() != 21) return 2;
    return total != 22;
}
