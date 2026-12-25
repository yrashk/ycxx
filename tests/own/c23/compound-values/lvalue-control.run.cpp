// [expr.assign] Built-in compound assignment yields the left operand as an lvalue.
int main() {
    int x = 4;
    int &alias = (x *= 3);
    if (&alias != &x || alias != 12) return 1;
    (x += 2) = 7;
    if (alias != 7) return 2;
    return 0;
}
