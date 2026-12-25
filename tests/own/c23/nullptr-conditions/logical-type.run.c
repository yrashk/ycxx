// N3096 6.5.1.1, 6.5.3.3 and 6.5.13-14. Check the C result type before promotion.
int main(void) {
    if (_Generic(!nullptr, int: 1, default: 0) != 1) return 1;
    if (_Generic(nullptr && 1, int: 1, default: 0) != 1) return 2;
    if (_Generic(0 || nullptr, int: 1, default: 0) != 1) return 3;
    return 0;
}
