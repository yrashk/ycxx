#include <cstring>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    char buf[32];
    std::strcpy(buf, "hello");
    std::strcat(buf, " world");
    CHECK(std::strlen(buf) == 11);
    CHECK(std::strcmp(buf, "hello world") == 0 && std::strncmp(buf, "help", 3) == 0);
    CHECK(std::strchr(buf, 'w') == buf + 6 && std::strrchr(buf, 'o') == buf + 7);
    CHECK(std::strstr(buf, "lo w") == buf + 3);
    int a[4] = {1, 2, 3, 4}, b[4];
    std::memcpy(b, a, sizeof a);
    CHECK(std::memcmp(a, b, sizeof a) == 0);
    std::memset(b, 0, sizeof b);
    CHECK(b[2] == 0);
    std::memmove(buf + 1, buf, 5);
    CHECK(std::strncmp(buf, "hhello", 6) == 0);
    return 0;
}
