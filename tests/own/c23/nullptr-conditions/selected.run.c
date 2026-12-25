// N3096 6.5.13-15. The selected operand runs exactly once.
int main(void) {
    int n = 0;
    if (nullptr && ++n) return 1;
    if (n != 0) return 2;
    if (!(nullptr || ++n)) return 3;
    if (n != 1) return 4;
    int value = nullptr ? ++n : n++;
    if (value != 1 || n != 2) return 5;
    if (++n && nullptr) return 6;
    if (n != 3 || (0 || nullptr)) return 7;
    return (!nullptr) != 1;
}
