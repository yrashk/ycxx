#include <system_error>
#include <cerrno>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::error_code ec = std::make_error_code(std::errc::no_such_file_or_directory);
    CHECK(ec && ec.value() == ENOENT && ec.category() == std::generic_category());
    CHECK(ec == std::errc::no_such_file_or_directory);
    CHECK(!ec.message().empty());
    std::error_code ok;
    CHECK(!ok);
    try {
        throw std::system_error(std::make_error_code(std::errc::permission_denied), "opening");
    } catch (const std::system_error& e) {
        CHECK(e.code() == std::errc::permission_denied);
        CHECK(std::string(e.what()).find("opening") != std::string::npos);
    }
    std::error_code sys(EACCES, std::system_category());
    CHECK(sys == std::errc::permission_denied);
    std::error_condition cond = ec.default_error_condition();
    CHECK(cond == std::errc::no_such_file_or_directory);
    return 0;
}
