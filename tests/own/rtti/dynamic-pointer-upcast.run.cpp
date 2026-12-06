// [expr.dynamic.cast] An accessible base pointer is adjusted, and null stays null.
struct Prefix { long first; };
struct Base { int value; };
struct Derived : Prefix, Base {};

int main() {
    Derived object;
    object.value = 17;
    Derived* pointer = &object;
    Base* base = dynamic_cast<Base*>(pointer);
    return base == static_cast<Base*>(pointer)
        && static_cast<void*>(base) != static_cast<void*>(pointer)
        && base->value == 17
        && dynamic_cast<Base*>(static_cast<Derived*>(nullptr)) == nullptr ? 0 : 1;
}
