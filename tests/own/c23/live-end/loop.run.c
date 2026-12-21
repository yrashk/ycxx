// N3096 6.8.5.3 and 6.9.1. Discard the result after zero or more iterations.
static int visit(int count, int *total) {
    for (int i = 0; i < count; ++i) {
        if (i == 3) return *total;
        ++*total;
    }
}

int main(void) {
    int total = 0;
    visit(0, &total);
    if (total != 0) return 1;
    visit(2, &total);
    if (total != 2) return 2;
    return visit(4, &total) != 5;
}
