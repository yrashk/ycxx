// N3220 6.4.5p5-6, 6.3.2.1 and 6.5.3.3. Inspect the bytes without modifying the literal.
static int read_empty(char *p) {
    return p[0];
}

static int check_units(const char *p) {
    if (p[0] != 'Q')
        return 1;
    if (p[1] != 0)
        return 2;
    if ((p[2] & 255) != 255)
        return 3;
    if (p[3] != 'A')
        return 4;
    if (p[4] != 0)
        return 5;
    return 0;
}

int main(void) {
    if (read_empty("") != 0)
        return 6;
    return check_units("Q\0" "\xff" "A");
}
