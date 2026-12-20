// [dcl.init.list]. C++ evaluates initializer clauses in source order.
static int next(int *counter) {
    return ++*counter;
}

int main() {
    int n = 0;
    int pair[] = {next(&n), next(&n)};
    return n != 2 || pair[0] != 1 || pair[1] != 2;
}
