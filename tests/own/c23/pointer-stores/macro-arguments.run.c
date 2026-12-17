// N3096 6.3.2.3p3, 6.5.2.2 and 6.5.16.1.
#define EMPTY ((void *)0)
static int empty(const char *value) {
    return EMPTY == value;
}

static int check(const char *value) {
    if (empty(value))
        return 1;
    value = EMPTY;
    if (!empty(value))
        return 2;
    if (!empty(EMPTY))
        return 3;
    return 0;
}

int main(void) {
    return check("x");
}
