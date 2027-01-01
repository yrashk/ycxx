// [expr.static.cast], [expr.unary.op] and [class.temporary].
// EXIT: 0
struct Logged { int value; };
int observe(const Logged *p) { return p->value; }
int main() {
    return observe(&static_cast<const Logged&>(Logged{37})) != 37;
}
