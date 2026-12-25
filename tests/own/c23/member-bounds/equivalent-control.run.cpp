// [dcl.array] and [expr.sizeof]. The bound counts elements.
struct Row { int items[2 + 3 * 4]; };
int main() {
    Row row{};
    row.items[13] = 17;
    return row.items[13] != 17 || sizeof(row.items) != 14 * sizeof(int);
}
