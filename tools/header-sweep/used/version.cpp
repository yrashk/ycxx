#include <version>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    int features = 0;
#if defined(__cpp_lib_optional) && __cpp_lib_optional >= 201606L
    ++features;
#endif
#if defined(__cpp_lib_format)
    ++features;
#endif
#if defined(__cpp_lib_ranges)
    ++features;
#endif
#if defined(__cpp_lib_span)
    ++features;
#endif
    CHECK(features == 4);
    CHECK(__cplusplus > 202302L);
    return 0;
}
