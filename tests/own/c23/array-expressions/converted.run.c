// N3096 6.3.1.2-3 and 6.7.10. Native targets have eight-bit bytes.
static int check(int value, int expected) {
    unsigned char bytes[4] = {value, [2] = (unsigned char)(value + 1)};
    bool flags[3] = {[1] = value, value - 256};
    if (bytes[0] != expected || bytes[1] || bytes[3]) return 1;
    if (bytes[2] != (expected + 1) % 256) return 2;
    if (flags[0] || flags[1] != (value != 0)) return 3;
    return flags[2] != (value != 256);
}

int main(void) {
    if (check(-1, 255)) return 1;
    if (check(0, 0)) return 2;
    return check(256, 0);
}
