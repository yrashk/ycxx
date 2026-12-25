// [stmt.dcl] and [expr.unary.op]. Retain the address across calls.
static int step() {
    static int values[2] = {3, 7};
    static int *p = &values[1];
    return (*p)++;
}

int main() {
    if (step() != 7) return 1;
    return step() != 8;
}
