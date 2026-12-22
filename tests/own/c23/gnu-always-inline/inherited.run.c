// N3220 6.2.2p3-5 and 6.7.5. The earlier declaration supplies internal linkage.
static int increment(int);
__inline __attribute__((always_inline())) int increment(int x) {
    return x + 1;
}
int main(void) {
    return increment(12) != 13;
}
