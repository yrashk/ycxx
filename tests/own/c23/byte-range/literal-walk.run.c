// N3220 6.3.1.1, 6.5.3.2 and 6.5.7. Both targets have eight-bit bytes.
static int walk(unsigned char *p, int n) {
    int total = 0;
    while (n > 0) {
        total += p[0];
        p++;
        n--;
    }
    return total;
}

static int first(const unsigned char *p) {
    return p[0];
}

int main(void) {
    unsigned char bytes[] = {17, 128, 255, 3};
    if (walk(bytes + 1, 3) != 386)
        return 1;
    if (walk(bytes + 4, 0) != 0)
        return 2;
    if (first(bytes + 2) != 255)
        return 3;
    return 0;
}
