// [expr.prim.id] and [expr.unary.op]. The name of an rvalue reference is an lvalue.
// EXIT: 0
struct Box { int x; };
Box source() { return Box{17}; }
int main() {
    Box&& named = source();
    int *p = &named.x;
    *p = 23;
    return named.x != 23;
}
