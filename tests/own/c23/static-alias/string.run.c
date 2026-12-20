// N3096 6.7.6.2, 6.7.8 and 6.7.10. The typedef supplies the exact bound.
typedef char Tag[3];
typedef unsigned char Buffer[5];

static char *tag(void) {
    static Tag text = "x\0" "y";
    return text;
}

int main(void) {
    static const Buffer padded = {"ab"};
    char *p = tag();
    if (p[0] != 'x' || p[1] || p[2] != 'y') return 1;
    if (padded[0] != 'a' || padded[1] != 'b' || padded[2] || padded[3] || padded[4]) return 2;
    p[1] = 'z';
    return tag()[1] != 'z' || p != tag();
}
