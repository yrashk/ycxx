// N3096 6.3.2.3 and 6.5. Walk one object's bytes through three character types.
static int inspect(unsigned long *p) {
    unsigned char *bytes = (unsigned char *)p;
    const char *plain = (const char *)p;
    const signed char *view = (const signed char *)p;
    unsigned int last = sizeof *p - 1;
    bytes[0] = 3;
    bytes[last] = 17;
    if (plain[last] != 17 || view[last] != 17) return 1;
    if (last != 0 && bytes[0] != 3) return 2;
    return 0;
}

int main(void) {
    unsigned long value = 0;
    return inspect(&value);
}
