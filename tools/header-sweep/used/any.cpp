#include <any>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::any a = 42;
    CHECK(a.has_value() && a.type() == typeid(int));
    CHECK(std::any_cast<int>(a) == 42);
    a = std::string("hello");
    CHECK(std::any_cast<std::string&>(a).size() == 5);
    CHECK(std::any_cast<int>(&a) == nullptr);
    try {
        (void)std::any_cast<double>(a);
        return 100;
    } catch (const std::bad_any_cast&) {
    }
    a.reset();
    CHECK(!a.has_value());
    return 0;
}
