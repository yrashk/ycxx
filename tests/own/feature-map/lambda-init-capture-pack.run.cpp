// [expr.prim.lambda.capture]: an init-capture introduces one new variable per pack element.
// XFAIL: ycxx pack expansion in init-captures is not supported yet (#350)
template<class... T> int sum(T... values) {
    auto add = [...copies = values] { return (0 + ... + copies); };
    return add();
}
int main() {
    return sum(20, 22) == 42 ? 0 : 1;
}
