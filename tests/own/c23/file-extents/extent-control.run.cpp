// [basic.scope.pdecl], [dcl.array]. Earlier declarators supply constant sizes.
int item, first[sizeof item / 2] = {17, 25}, second[sizeof first / sizeof item + 1] = {};

int main() {
    if (sizeof second != 3 * sizeof(int) || second[2] != 0) return 1;
    second[2] = first[0] + first[1];
    return second[2] != 42;
}
