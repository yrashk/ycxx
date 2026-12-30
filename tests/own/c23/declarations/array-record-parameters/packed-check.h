// On Apple arm64 the ninth int occupies four bytes on the stack.
// The values around each record expose any misplaced stack padding.
int check_stack(int a, int b, int c, int d, int e, int f, int g, int h, int i,
                struct Single one, int middle, struct Triple three, int tail) {
    if (a != 1 || b != 2 || c != 3 || d != 4) return 5;
    if (e != 5 || f != 6 || g != 7 || h != 8 || i != 9) return 6;
    if (one.lane[0] != -41 || middle != 43) return 7;
    if (three.lane[0] != -47 || three.lane[1] != 53 || three.lane[2] != -59) return 8;
    return tail != 61;
}
