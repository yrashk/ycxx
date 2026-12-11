#include <source_location>
#include <string_view>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
std::source_location where(std::source_location loc = std::source_location::current()) { return loc; }
void named_function(int& line, std::string_view& fn) {
    auto here = std::source_location::current();
    line = static_cast<int>(here.line());
    fn = here.function_name();
}
int main() {
    auto loc = where();
    CHECK(loc.line() == 11);
    CHECK(std::string_view(loc.file_name()).ends_with("source_location.cpp"));
    CHECK(loc.column() > 0);
    int line = 0;
    std::string_view fn;
    named_function(line, fn);
    CHECK(line == 6 && fn.find("named_function") != std::string_view::npos);
    return 0;
}
