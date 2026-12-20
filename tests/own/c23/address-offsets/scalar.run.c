// N3096 6.5.6 and 6.6. A scalar acts as a single-element array for addition.
static long cell = 17;
static long *past = &cell + 1;
long *back = (&cell + 1) - 1;

int main(void) {
    if (past - &cell != 1 || back != &cell || *back != 17) return 1;
    *(past - 1) = 31;
    return *back != 31;
}
