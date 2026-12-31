// N3220 6.5.2.1, 6.5.18 and 6.7.3.3. Compatibility with unsigned int does not merge enum tags.
// EXIT: 0
enum A { a = 0 };
enum B : unsigned int { b };
enum C : unsigned int { c };
int probe(void) {
    enum A x = a;
    if (_Generic(x, enum B: 1, default: 0)) return 1;
    if (!_Generic(((x)), enum A: 1, default: 0)) return 2;
    if (_Generic(((void)0, b), enum C: 1, default: 0)) return 3;
    if (!_Generic(((void)0, b), enum B: 1, default: 0)) return 4;
    if (!_Generic((((void)0, (b))), unsigned int: 1, default: 0)) return 5;
    if (_Generic((((b))), enum C: 1, default: 0)) return 6;
    return 0;
}
int main(void) { return probe(); }
