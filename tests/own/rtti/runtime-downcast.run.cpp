// [expr.dynamic.cast] The runtime checks both a successful downcast and an object
// of a different derived type.
struct Base { virtual ~Base() {} };
struct Derived : Base {};
struct Other : Base {};

int main() {
    Derived object;
    Other other;
    Base* base = &object;
    Base* mismatch = &other;
    return dynamic_cast<Derived*>(base) == &object
        && dynamic_cast<Derived*>(mismatch) == nullptr ? 0 : 1;
}
