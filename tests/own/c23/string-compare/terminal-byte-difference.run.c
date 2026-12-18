// N3220 6.3.1.1, 6.5.5 and 6.8.6.4p2. The targets have eight-bit bytes.
static int difference(const char *left, const char *right) {
    int i = 0;
    for (;;) {
        unsigned char a = (unsigned char)left[i];
        unsigned char b = (unsigned char)right[i];
        if (a != b)
            return a - b;
        if (a == 0)
            return 0;
        ++i;
    }
}

int main(void) {
    if (difference("Q\xff", "Q\x01") != 254)
        return 1;
    if (difference("\x7f", "\x80") != -1)
        return 2;
    if (difference("A\0x", "A\0y") != 0)
        return 3;
    if (difference("", "") != 0)
        return 4;
    if (difference("", "\xff") != -255)
        return 5;
    return 0;
}
