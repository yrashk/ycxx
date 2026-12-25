// [expr.add] and [expr.unary.op]. Form one-past and interior pointers.
static int row[3] = {3, 5, 7};
int *past = row + 3;
int *middle = &row[1];

int main() {
    if (past - middle != 2 || *middle != 5) return 1;
    *middle = 11;
    return *(past - 2) != 11;
}
