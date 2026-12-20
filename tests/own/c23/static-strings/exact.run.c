// N3096 6.2.4 and 6.7.10. Only the final null is omitted.
static int visit(int later) {
    static signed char exact[3] = {"x\0y",};
    static const unsigned char tag[2] = "xy";
    if (sizeof exact != 3 || sizeof tag != 2) return 1;
    if (tag[0] != 'x' || tag[1] != 'y' || exact[2] != 'y') return 2;
    if (later) return exact[0] != -3 || exact[1] != 'z';
    if (exact[0] != 'x' || exact[1]) return 3;
    exact[0] = -3;
    exact[1] = 'z';
    return 0;
}

int main(void) {
    if (visit(0)) return 1;
    return visit(1);
}
