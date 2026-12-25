int main(void) {
    struct Sample a[3] = {{1, 2, 3, 4}, {5, 6, 7, 8}, {9, 10, 11, 12}};
    if (local(-3) != 65530 || local(19) != 38) return 1;
    if (replace(a + 1, -32768, 65539U)) return 2;
    if (a[1].delta != -32768 || a[1].key != 3 || a[1].before != 5 || a[1].after != 8) return 3;
    if (advance(a, 1, -1) != 2) return 4;
    if (a[1].delta != -1 || a[1].key != 65535 || a[1].before != 5 || a[1].after != 8) return 5;
    if (a[0].before != 1 || a[0].delta != 2 || a[0].key != 3 || a[0].after != 4) return 6;
    return a[2].before != 9 || a[2].delta != 10 || a[2].key != 11 || a[2].after != 12;
}
