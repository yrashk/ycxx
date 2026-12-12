#include <typeinfo>
#include <cstring>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
struct Base { virtual ~Base() = default; };
struct Derived : Base {};
struct Other : Base {};
int main() {
    Derived d;
    Base& b = d;
    CHECK(typeid(b) == typeid(Derived) && typeid(b) != typeid(Base));
    CHECK(typeid(int) == typeid(const int));
    CHECK(std::strlen(typeid(double).name()) > 0);
    CHECK(typeid(Derived).before(typeid(Other)) != typeid(Other).before(typeid(Derived)));
    try {
        Other& o = dynamic_cast<Other&>(b);
        (void)o;
        return 100;
    } catch (const std::bad_cast&) {
    }
    Base* nb = nullptr;
    try {
        (void)typeid(*nb);
        return 101;
    } catch (const std::bad_typeid&) {
    }
    return 0;
}
