// N3096 6.2.2p4. Each declarator inherits linkage from its own visible declaration.
typedef int Count;
static Count local = 3;
int total;

static int update(void) {
    extern Count local, total;
    extern int local;
    extern int total;
    static int *saved = &local;
    if (saved != &local) return 1;
    total += local;
    ++*saved;
    return 0;
}

int main(void) {
    if (update() || total != 3 || local != 4) return 1;
    if (update() || total != 7 || local != 5) return 2;
    return 0;
}
