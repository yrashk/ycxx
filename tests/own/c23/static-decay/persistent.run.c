// N3096 6.2.4 and 6.4.5. A store replaces the pointer without modifying a literal.
static int check(int later) {
    static const char *p = {"q\0" "r",};
    if (later) return p != nullptr;
    if (*p != 'q' || p[1] || p[2] != 'r' || p[3]) return 1;
    p = nullptr;
    return 0;
}

int main(void) {
    if (check(0)) return 1;
    return check(1);
}
