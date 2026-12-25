// [expr.comma] and [expr.sizeof]. The C++ result retains the right operand's value category.
static int marker() {
    return 1;
}

int main() {
    int data[] = {4, 6, 8};
    if (sizeof(marker(), data) != sizeof(data))
        return 1;
    if (&(marker(), data[1]) != &data[1])
        return 2;
    return 0;
}
