// [dcl.init.string]. Both arrays have room for the final null character.
int main() {
    signed char left[] = "a\0b";
    const unsigned char right[4] = "xy";
    if (sizeof left != 4 || left[1] || left[2] != 'b' || left[3]) return 1;
    if (right[0] != 'x' || right[1] != 'y' || right[2] || right[3]) return 2;
    left[0] = -1;
    return left[0] != -1;
}
