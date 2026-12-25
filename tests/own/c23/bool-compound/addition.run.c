// N3096 6.5.6 and 6.5.16.1. Ordinary addition permits the integer first.
static bool add(bool b, const int *p) {
    b = b + p;
    return b;
}

int main(void) {
    int value = 0;
    if (!add(false, &value)) return 1;
    if (!add(true, &value)) return 2;
    return 0;
}
