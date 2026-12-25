// N3096 6.2.4 and 6.8.5.3. Continue executes the step, break leaves the current value.
static int visit(int stop) {
    int sum = 0;
    for (static int i = 1; i < 7; ++i) {
        if (i == stop) break;
        if (i == 2) continue;
        sum += i;
    }
    return sum;
}

int main(void) {
    if (visit(4) != 4) return 1;
    if (visit(6) != 9) return 2;
    if (visit(0) != 6) return 3;
    return visit(0) != 0;
}
