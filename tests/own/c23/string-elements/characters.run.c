// N3096 6.4.5 and 6.7.10. A complete string initializes the whole array.
int main(void) {
    char exact[2] = {"a" "b",};
    char whole[] = {"a" "b",};
    char one[] = {"a" "b"[1],};
    if (exact[0] != 'a' || exact[1] != 'b') return 1;
    if (sizeof whole != 3 || whole[0] != 'a' || whole[1] != 'b' || whole[2]) return 2;
    return sizeof one != 1 || one[0] != 'b';
}
