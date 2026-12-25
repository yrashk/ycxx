// N3096 6.2.1. The new name hides the outer object in its initializer.
static int distinct(const int *a, const int *b) {
    return a != b;
}

int main(void) {
    int x = 8;
    int *outside = &x;
    {
        const int (x) = distinct(&(x), outside);
        if (x != 1) return 1;
    }
    return x != 8;
}
