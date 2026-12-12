#include <typeindex>
#include <unordered_map>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::unordered_map<std::type_index, std::string> names;
    names[typeid(int)] = "int";
    names[typeid(double)] = "double";
    names[typeid(std::string)] = "string";
    CHECK(names.size() == 3);
    CHECK(names.at(std::type_index(typeid(double))) == "double");
    std::type_index a(typeid(int)), b(typeid(int)), c(typeid(char));
    CHECK(a == b && a != c && a.hash_code() == b.hash_code());
    CHECK((a < c) != (c < a));
    CHECK(a.name() != nullptr);
    return 0;
}
