// N3096 6.7.3, 6.7.6.1 and 6.7.10p11. Qualifiers on each side of the star are independent.
struct Entry;
int qualified(int value) {
    const struct Entry *volatile incoming;
    volatile struct Entry *const outgoing;
    struct Entry *const fixed;
    return value;
}
