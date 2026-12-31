int main(void) {
    int a = 11;
    const int b = -4;
    if (compare_locals(compare, -8, 3) != -11 || calls != 1) return 1;
    if (compare_pointers(compare, &a, &b) != 15 || calls != 2) return 2;
    if (compare_pointers(compare, &a, &a) != 42 || calls != 3) return 3;
    if (compare_null(compare, &b) != 16 || calls != 4) return 4;
    if (compare_null(compare, 0) != 99 || calls != 5) return 5;
    if (change_local(change_value, -7) != 13 || calls != 6) return 6;
    return 0;
}
