// N3096 6.3.2.1p2 and 6.5.3.2p3. Address formation retains the object's const qualification.
static int read_value(const int *p) {
    return *p;
}

static int check(const int value) {
    const int local = 13;
    const int *p = &(local);
    if (read_value(p) != 13)
        return 1;
    if (read_value(&value) != 23)
        return 2;
    return 0;
}

int main(void) {
    return check(23);
}
