// N3220 6.4.5, 6.5.3.2 and 6.5.5. Recover the byte regardless of plain char signedness.
static int difference(const char *left, const char *right, int i) {
    return (unsigned char)left[i] - (unsigned char)right[i];
}

int main(void) {
    if (difference("a\xff", "b\x01", 1) != 254)
        return 1;
    if (difference("a\x01", "b\x80", 1) != -127)
        return 2;
    return 0;
}
