// [namespace.udecl] A derived constructor hides the corresponding inherited constructor.
struct Base {
    int value;
    explicit Base(int n) : value(n) {}
    explicit Base(double) : value(30) {}
};

struct Derived : Base {
    using Base::Base;
    explicit Derived(int n) : Base(n + 9) {}
};

int main() {
    Derived written(1);
    Derived inherited(2.5);
    return written.value == 10 && inherited.value == 30 ? 0 : 1;
}
