// [expr.unary.op] and [expr.sub]. Check only addresses of existing objects.
static int inspect(int value) {
    int data[] = {7, 12};
    int *p = &((value));
    *p = 31;
    if (value != 31)
        return 1;
    if (&data[1] != data + 1)
        return 2;
    return 0;
}

int main() {
    return inspect(14);
}
