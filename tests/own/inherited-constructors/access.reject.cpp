// [namespace.udecl] The inherited constructor has the access of the base constructor,
// regardless of the access of the constructor using-declaration.
struct Base {
    explicit Base(int) {}
protected:
    explicit Base(double) {}
};

struct Derived : Base {
    using Base::Base;
};

void construct() {
    Derived allowed(1);
    Derived denied(1.5); //! error
}
