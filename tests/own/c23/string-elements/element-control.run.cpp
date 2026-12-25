// [expr.sub] and [dcl.init.string]. Distinguish indexing from whole-array initialization.
static int check(int index) {
    int values[] = {"ab" "c"[index], "xy"[1]};
    char text[] = {"ab" "c",};
    if (sizeof values != 2 * sizeof(int) || sizeof text != 4) return 1;
    return values[0] != text[index] || values[1] != 'y';
}

int main() {
    return check(1) || check(3);
}
