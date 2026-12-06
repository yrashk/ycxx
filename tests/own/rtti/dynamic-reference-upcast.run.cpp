// [expr.dynamic.cast] The result designates the base subobject and retains the requested
// qualification and reference category.
struct Prefix { long first; };
struct Base { int value; };
struct Derived : Prefix, Base {};

int qualify(Base&) { return 0; }
int qualify(const Base&) { return 1; }
int category(const Base&) { return 1; }
int category(const Base&&) { return 2; }

int main() {
    Derived object;
    object.value = 17;
    const Base& reference = dynamic_cast<const Base&>(object);
    return &reference == static_cast<Base*>(&object)
        && reference.value == 17
        && &dynamic_cast<Derived&>(object) == &object
        && qualify(dynamic_cast<const Base&>(object)) == 1
        && category(dynamic_cast<const Base&&>(object)) == 2 ? 0 : 1;
}
