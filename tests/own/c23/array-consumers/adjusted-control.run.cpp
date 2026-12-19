// [dcl.fct], [expr.sizeof]. Array parameters adjust to pointers, aliases retain size.
typedef int Row[3];
int inspect(const int *p);

int inspect(const Row p) {
    ++p;
    return *p;
}

int main() {
    int input[] = {13, 42, 19};
    if (sizeof(Row) != 3 * sizeof(int)) return 1;
    return inspect(input) != 42;
}
