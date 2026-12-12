#include <exception>
#include <stdexcept>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
struct MyError : std::exception {
    const char* what() const noexcept override { return "mine"; }
};
int main() {
    std::exception_ptr ep;
    try {
        throw MyError{};
    } catch (const std::exception& e) {
        CHECK(e.what()[0] == 'm');
        ep = std::current_exception();
    }
    CHECK(ep != nullptr);
    try {
        std::rethrow_exception(ep);
    } catch (const MyError&) {
    } catch (...) {
        return 100;
    }
    auto ep2 = std::make_exception_ptr(42);
    try { std::rethrow_exception(ep2); } catch (int v) { CHECK(v == 42); }
    try {
        try { throw std::runtime_error("inner"); }
        catch (...) { std::throw_with_nested(std::logic_error("outer")); }
    } catch (const std::logic_error& e) {
        try { std::rethrow_if_nested(e); } catch (const std::runtime_error& r) { CHECK(r.what()[0] == 'i'); }
    }
    CHECK(std::uncaught_exceptions() == 0);
    return 0;
}
