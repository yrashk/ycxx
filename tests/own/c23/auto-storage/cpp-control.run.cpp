// C++ [dcl.init] and [stmt.for]. Cover both stored and empty-initialized objects.
int main() {
    int data[3];
    int *cursor;
    int *empty = {};
    int total = {};
    cursor = data;
    int i;
    for (i = 0; i < 3; ++i) {
        cursor[i] = i + 2;
        total += data[i];
    }
    if (empty != nullptr || total != 9)
        return 1;
    for (i = 13; i < 7; ++i)
        return 2;
    if (i != 13)
        return 3;
    return 0;
}
