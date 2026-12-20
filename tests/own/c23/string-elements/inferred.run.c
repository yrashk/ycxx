// N3096 6.4.5, 6.5.2.1 and 6.7.10. Count elements after subscripting.
int main(void) {
    int first[1] = {"ab"[0]};
    int codes[] = {"a" "bc"[2], "x\0y"[1], "23"[1] - '0',};
    if (first[0] != 'a' || sizeof codes != 3 * sizeof(int)) return 1;
    return codes[0] != 'c' || codes[1] != 0 || codes[2] != 3;
}
