#include <cstdlib>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
static int cmp(const void* a, const void* b) { return *static_cast<const int*>(a) - *static_cast<const int*>(b); }
int main() {
    CHECK(std::atoi("123") == 123);
    CHECK(std::strtol("ff", nullptr, 16) == 255);
    CHECK(std::strtod("2.5", nullptr) == 2.5);
    int arr[] = {4, 1, 3, 2};
    std::qsort(arr, 4, sizeof(int), cmp);
    CHECK(arr[0] == 1 && arr[3] == 4);
    int key = 3;
    CHECK(std::bsearch(&key, arr, 4, sizeof(int), cmp) == &arr[2]);
    void* p = std::malloc(64);
    CHECK(p != nullptr);
    p = std::realloc(p, 128);
    std::free(p);
    CHECK(std::abs(-7) == 7 && std::div(7, 2).rem == 1);
    CHECK(std::getenv("YCXX_SWEEP_SURELY_UNSET_VAR") == nullptr);
    std::srand(1);
    int r = std::rand();
    CHECK(r >= 0 && r <= RAND_MAX);
    return EXIT_SUCCESS;
}
