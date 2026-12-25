// N3096 6.2.2 and 6.9.2. A later file definition supplies the initial value.
static int bump(void) {
    extern int count;
    static int *saved = &count;
    *saved += 3;
    return count;
}

int count = 7;

int main(void) {
    if (bump() != 10) return 1;
    count = 14;
    return bump() != 17;
}
