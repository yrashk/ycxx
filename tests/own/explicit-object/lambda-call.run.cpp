// [expr.prim.lambda.general]/6: a placeholder on the explicit object parameter forms a generic lambda.
// XFAIL: ycxx explicit object parameters on lambdas are not supported yet (#1791)
int main() {
    auto identity = [](this auto self, int value) { return value; };
    return identity(31) != 31;
}
