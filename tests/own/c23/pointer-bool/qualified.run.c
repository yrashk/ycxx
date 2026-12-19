// N3096 6.3.1.2, 6.5.4, 6.5.16.1 and 6.7.10. Check both pointer states.
static int check(const int *object, const void *opaque, int expected) {
    bool a = object;
    bool b = opaque;
    if (a != expected || b != expected) return 1;
    a = !a;
    b = !b;
    if ((a = opaque) != expected || a != expected) return 2;
    if ((b = object) != expected || b != expected) return 3;
    if ((bool)object != expected || (bool)opaque != expected) return 4;
    return 0;
}

int main(void) {
    int value = 0;
    if (check(&value, &value, 1)) return 1;
    if (check(nullptr, 0, 0)) return 2;
    return 0;
}
