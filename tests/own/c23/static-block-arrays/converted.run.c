// N3096 6.3.1.2-3 and 6.7.10. The native targets use eight-bit bytes.
typedef unsigned char Byte;

static int check(int later) {
    static bool flags[4] = {256, 0, -2};
    static Byte bytes[2 + 2] = {-1, 17 * 16, 1 ? 8 : 1 / 0,};
    if (!flags[0] || flags[1] || !flags[2]) return 1;
    if (bytes[0] != 255 || bytes[1] != 16 || bytes[2] != 8) return 2;
    if (later) return !flags[3] || bytes[3] != 7;
    if (flags[3] || bytes[3]) return 3;
    flags[3] = 9;
    bytes[3] = 7;
    return 0;
}

int main(void) {
    if (check(0)) return 1;
    return check(1);
}
