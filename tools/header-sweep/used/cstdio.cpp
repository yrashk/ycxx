#include <cstdio>
#include <cstring>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    char buf[64];
    int n = std::snprintf(buf, sizeof buf, "%d-%s-%.2f", 42, "x", 1.5);
    CHECK(n == 9 && std::strcmp(buf, "42-x-1.50") == 0);
    int a = 0; char word[16];
    CHECK(std::sscanf("17 apples", "%d %15s", &a, word) == 2 && a == 17);
    std::FILE* f = std::tmpfile();
    CHECK(f != nullptr);
    std::fputs("line one\n", f);
    std::fprintf(f, "%d\n", 99);
    std::rewind(f);
    char line[32];
    CHECK(std::fgets(line, sizeof line, f) && std::strcmp(line, "line one\n") == 0);
    int v = 0;
    CHECK(std::fscanf(f, "%d", &v) == 1 && v == 99);
    std::fclose(f);
    std::puts("cstdio ok");
    return 0;
}
