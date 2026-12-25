// N3096 6.7.10. An overridden initializer may be evaluated once or skipped.
static int record(int *count) {
    ++*count;
    return 12;
}

int main(void) {
    int optional = 0;
    int required = 0;
    int row[] = {[1] = record(&optional), [0] = 8, [1] = ++required};
    if (optional != 0 && optional != 1) return 1;
    if (required != 1) return 2;
    return row[0] != 8 || row[1] != 1;
}
