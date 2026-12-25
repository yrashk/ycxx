// N3220 6.8.6.4p2 and 6.8.7.4p2. The inner break cannot exit the outer loop.
static int count(void) {
    int n = 0;
    for (;;) {
        do {
            ++n;
            break;
        } while (n < 5);
        if (n >= 2)
            return n;
    }
}

int main(void) {
    if (count() != 2)
        return 1;
    return 0;
}
