// [expr.typeid] The type of a polymorphic glvalue comes from the object.
#include <typeinfo>

struct Base { virtual ~Base() {} };
struct Derived : Base {};

int main() {
    Base base;
    Derived derived;
    Base& object = derived;
    return typeid(object) == typeid(Derived) && typeid(object) != typeid(base) ? 0 : 1;
}
