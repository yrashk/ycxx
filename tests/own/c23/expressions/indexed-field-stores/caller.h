int main() {
    Slot a[3] = {{17, 2, 3, Free}, {23, 4, 5, Free}, {31, 6, 7, Free}};
    if (put(a, 1, -9)) return 1;
    if (a[1].guard != 23 || a[1].delta != -9 || a[1].code != 0xfffffff7U || a[1].mark != Taken) return 2;
    if (a[0].guard != 17 || a[0].delta != 2 || a[0].code != 3 || a[0].mark != Free) return 3;
    if (a[2].guard != 31 || a[2].delta != 6 || a[2].code != 7 || a[2].mark != Free) return 4;
    if (put(a + 2, -1, 11)) return 5;
    return a[1].guard != 23 || a[1].delta != 11 || a[1].code != 11 || a[1].mark != Taken;
}
