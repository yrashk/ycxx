#include <stdexcept>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int checked_div(int a, int b) {
    if (b == 0) throw std::invalid_argument("division by zero");
    if (a < 0) throw std::domain_error("negative");
    return a / b;
}
int main() {
    CHECK(checked_div(10, 2) == 5);
    try { checked_div(1, 0); return 100; }
    catch (const std::invalid_argument& e) { CHECK(std::string(e.what()) == "division by zero"); }
    try { checked_div(-1, 1); return 101; }
    catch (const std::logic_error& e) { CHECK(std::string(e.what()) == "negative"); }
    try { throw std::out_of_range("index"); }
    catch (const std::exception& e) { CHECK(e.what()[0] == 'i'); }
    try { throw std::overflow_error(std::string("big")); }
    catch (const std::runtime_error& e) { CHECK(std::string(e.what()) == "big"); }
    std::runtime_error copy("orig");
    std::runtime_error other = copy;
    CHECK(std::string(other.what()) == "orig");
    return 0;
}
