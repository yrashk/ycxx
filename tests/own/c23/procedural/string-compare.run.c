// WG14 N3096 6.5.2.1, 7.26.4p1, 7.26.4.2. The first differing bytes
// determine the sign of the comparison, interpreted as unsigned char.
static int compare_bytes(const char *left, const char *right) {
    for (unsigned i = 0; ; ++i) {
        unsigned char a = (unsigned char)left[i];
        unsigned char b = (unsigned char)right[i];
        if (a != b)
            return a < b ? -1 : 1;
        if (a == 0)
            return 0;
    }
}

int main(void) {
    if (compare_bytes("", "") != 0)
        return 1;
    if (compare_bytes("123", "1234") >= 0)
        return 2;
    if (compare_bytes("1234", "123") <= 0)
        return 3;
    if (compare_bytes("1290", "1289") <= 0)
        return 4;
    if (compare_bytes("5\0x", "5\0y") != 0)
        return 5;
    if (compare_bytes("\x7f", "\x80") >= 0)
        return 6;
    return 0;
}
