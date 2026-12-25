// PEER: provider.cpp
// N3096 6.2.2 and 6.6. Both address constants refer to definitions in another unit.
extern int supplied;
extern int data[];
int observe(void);

int main(void) {
    static int *number = &supplied;
    static int *base = data;
    if (number != &supplied || base != data) return 1;
    if (*number != 5 || *base != 13) return 2;
    *number = 23;
    *base = 31;
    if (observe()) return 3;
    return *number != 41 || *base != 43;
}
