// N3096 6.2.2p3-5. Both definitions inherit earlier internal linkage.
// PEER: other.c
static int plain(int);
static int explicit_storage(int);
int other(void);

inline int plain(int x) {
    return x + 3;
}

extern inline int explicit_storage(int x) {
    return x * 5;
}

int main(void) {
    if (plain(7) != 10 || explicit_storage(7) != 35) return 1;
    return other() != 17;
}
