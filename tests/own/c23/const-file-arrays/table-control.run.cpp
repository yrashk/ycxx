// [dcl.init.aggr] and [dcl.init.string]. Check the inferred bounds and zero fill.
static const int row[] = {3, 4};
static const int zeros[2] = {};
static const char text[] = "abc";

int main() {
    if (sizeof row != 2 * sizeof(int) || row[0] != 3 || row[1] != 4) return 1;
    if (zeros[0] != 0 || zeros[1] != 0) return 2;
    return sizeof text != 4 || text[2] != 'c' || text[3];
}
