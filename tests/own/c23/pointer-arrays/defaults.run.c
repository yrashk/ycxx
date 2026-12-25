// N3096 6.7.10. Explicit stores precede every read of an uninitialized array.
int main(void) {
    int n = 13;
    int *bare[2];
    int *empty[2] = {};
    void *partial[3] = {&n};
    if (empty[0] || empty[1] || partial[1] || partial[2]) return 1;
    bare[0] = partial[0];
    bare[1] = empty[0];
    if (bare[0] != &n || bare[1]) return 2;
    *bare[0] = 17;
    return n != 17;
}
