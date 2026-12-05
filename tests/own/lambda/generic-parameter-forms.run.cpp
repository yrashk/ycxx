// [expr.prim.lambda.general]/6: both a placeholder parameter and a written template head form a generic lambda.
int main() {
    auto abbreviated = [](int value, auto) { return value; };
    auto written = []<class T>(T value) { return static_cast<int>(value); };
    if (abbreviated(17, false) != 17 || abbreviated(19, 3L) != 19) return 1;
    if (written(23L) != 23 || written(29) != 29) return 2;
    return 0;
}
