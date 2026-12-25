int main(void) {
    struct Row a[3] = {{1, 2, 9, 4}, {5, -17, 65530, 8}, {11, 12, 13, 14}};
    if (combine(a, 1, 0) != 2 || a[1].key != 3 || a[1].delta != -17) return 1;
    if (combine(a, 1, 1) != 2 || a[1].key != 6) return 2;
    if (adjust(a + 1, -23, 65537U) != -40 || a[1].key != 7) return 3;
    if (a[1].first != 5 || a[1].last != 8 || a[1].delta != -40) return 4;
    if (a[0].first != 1 || a[0].delta != 2 || a[0].key != 9 || a[0].last != 4) return 5;
    if (a[2].first != 11 || a[2].delta != 12 || a[2].key != 13 || a[2].last != 14) return 6;
    return local(7) != 65536;
}
