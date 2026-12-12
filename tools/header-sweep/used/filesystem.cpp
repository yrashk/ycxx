#include <filesystem>
#include <fstream>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
namespace fs = std::filesystem;
int main() {
    fs::path p = "/usr/local/include/file.tar.gz";
    CHECK(p.filename() == "file.tar.gz" && p.extension() == ".gz" && p.stem() == "file.tar");
    CHECK(p.parent_path() == "/usr/local/include" && p.is_absolute());
    fs::path q = fs::path("a") / "b" / "c.txt";
    CHECK(q.generic_string() == "a/b/c.txt");
    CHECK(q.replace_extension(".md").string() == "a/b/c.md");
    fs::path dir = fs::temp_directory_path() / "ycxx-header-sweep-fs";
    fs::remove_all(dir);
    CHECK(fs::create_directories(dir / "sub"));
    { std::ofstream(dir / "sub" / "f.txt") << "12345"; }
    CHECK(fs::exists(dir / "sub" / "f.txt") && fs::file_size(dir / "sub" / "f.txt") == 5);
    int count = 0;
    for (const auto& e : fs::recursive_directory_iterator(dir)) count += e.is_regular_file();
    CHECK(count == 1);
    CHECK(fs::remove_all(dir) == 3);
    CHECK(!fs::exists(dir));
    return 0;
}
