// N3096 6.2.5, 6.4.5 and 6.7.10. Native targets have eight-bit bytes.
static int first(const signed char *p) {
    return p[0];
}

static int second(unsigned char *p) {
    return p[1];
}

int main(void) {
    const signed char left[] = "\xff" "A\0z";
    unsigned char right[] = "b\x80" "F";
    if (sizeof left != 5 || sizeof right != 4) return 1;
    if (first(left) != -1 || left[1] != 'A') return 2;
    if (left[2] != 0 || left[3] != 'z' || left[4] != 0) return 3;
    if (second(right) != 128 || right[2] != 'F' || right[3] != 0) return 4;
    right[1] = 255;
    return second(right) != 255;
}
