// N3096 6.5.3.2p3. Neither operator in &* is evaluated, even for a null pointer.
static int check(const int *p) {
    const int *q = &*p;
    return q == p;
}

int main(void) {
    int values[] = {7};
    if (!check(nullptr))
        return 1;
    if (!check(values))
        return 2;
    return 0;
}
