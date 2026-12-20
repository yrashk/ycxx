// N3096 6.4.5 and 6.7.10. Only the exact fit drops the terminating byte.
static const char text[] = "abc";
static const signed char exact[3] = "xyz";
static const unsigned char padded[6] = {"a\0" "b",};

int main(void) {
    if (sizeof text != 4 || text[0] != 'a' || text[2] != 'c' || text[3]) return 1;
    if (sizeof exact != 3 || exact[0] != 'x' || exact[2] != 'z') return 2;
    if (padded[0] != 'a' || padded[1] || padded[2] != 'b') return 3;
    return padded[3] || padded[4] || padded[5];
}
