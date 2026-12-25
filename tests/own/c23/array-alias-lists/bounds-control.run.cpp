// [dcl.typedef]. An earlier array name contributes to a later bound.
typedef int Pair[2], *Cursor, Row[sizeof(Pair) / sizeof(int) + 1];

int main() {
    Row values = {3, 5, 9};
    Cursor p = values;
    return sizeof values != 3 * sizeof(int) || p[2] != 9;
}
