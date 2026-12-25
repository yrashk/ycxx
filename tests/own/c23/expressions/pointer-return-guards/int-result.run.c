// N3096 §§6.5.3.3p5, 6.5.13p3, 6.5.14p3. Observe the type before promotion.
int check(const int *p) {
    if (!_Generic(!p, int: 1, default: 0)) return 1;
    if (!_Generic(p && p, int: 1, default: 0)) return 2;
    if (!_Generic(p || p, int: 1, default: 0)) return 3;
    return 0;
}

int main(void) {
    return check(0);
}
