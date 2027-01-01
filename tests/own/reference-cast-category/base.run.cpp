// [expr.static.cast] and [over.ics.rank]. The derived-to-base conversion retains const.
// EXIT: 0
struct Base {};
struct Derived : Base {};
int select(Base&) { return 1; }
int select(const Base&) { return 2; }
int main() {
    Derived d;
    if (select(static_cast<const Base&>(d)) != 2) return 1;
    return select((const Base&)d) != 2;
}
