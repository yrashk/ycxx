// The native side of linux_local_unwind's obligations (#1932): the thrower, the catcher, the
// deallocation function and the expected logs. They run the same against the peer compiler's own
// build of the scenarios.
#include <cstddef>
#include <cstdlib>

extern "C" void aggregate(int*);
extern "C" void aggregate_base(int*);
extern "C" void constructed(int*);
extern "C" void delegated(int*);
extern "C" void allocated(int*);
extern "C" void placed(int*);
extern "C" int guarded(int*, int);
extern "C" void captured(int*);
extern "C" void owned(int*);

namespace {
struct Failure final {
    int at;
};

int throw_at = -1;
int* current = nullptr;  // the running scenario's log
}

extern "C" void raise_at(int at) {
    if (at == throw_at)
        throw Failure{at};
}

extern "C" int raise_value(int at) {
    raise_at(at);
    return 1;
}

extern "C" void keep(const void* object) {
    static const void* volatile kept;
    kept = object;
}

// The usual sized deallocation function, which a new-expression whose initialization throws and
// a delete-expression call ([expr.new]/28, [expr.delete]).
void operator delete(void* storage, std::size_t) noexcept {
    if (current) *current = *current * 10 + 8;
    std::free(storage);
}
void operator delete(void* storage) noexcept { std::free(storage); }

namespace {
// The log a scenario leaves when `at` throws, or -1 if the exception did not arrive as thrown.
template <class F>
int logged(int at, F scenario) {
    throw_at = at;
    int log = 0;
    current = &log;
    try {
        scenario(&log);
    } catch (const Failure& failure) {
        current = nullptr;
        return failure.at == at ? log : -1;
    } catch (...) {
        current = nullptr;
        return -1;
    }
    current = nullptr;
    return at < 0 ? log : -1;
}

struct Case {
    int at;  // -1: nothing throws
    int expected;
};

// 0, or `code` plus the index of the first case whose log differs.
template <int N, class F>
int check(int code, const Case (&cases)[N], F scenario) {
    for (int i = 0; i < N; ++i)
        if (logged(cases[i].at, scenario) != cases[i].expected) return code + i;
    return 0;
}

constexpr Case aggregate_cases[] = {{-1, 321}, {1, 321}, {2, 321}};
constexpr Case base_cases[] = {{-1, 654321}, {3, 321}, {4, 54321}};
constexpr Case constructed_cases[] = {{-1, 4321}, {5, 321}, {6, 4321}};
constexpr Case delegated_cases[] = {{-1, 3921}, {7, 21}, {8, 3921}};
constexpr Case allocated_cases[] = {{-1, 281}, {9, 281}, {10, 1}};
// The placement function appends 6 plus the slot (#1135).
constexpr Case placed_cases[] = {{-1, 321}, {13, 271}, {14, 61}};
// The first pass throws, so the second initializes the variable; later ones do not.
constexpr Case guarded_cases[] = {{12, 1}, {-1, 51}, {-1, 51}};
constexpr Case captured_cases[] = {{-1, 885342}, {3, 842}, {5, 88342}, {8, 885342}};
constexpr Case owned_cases[] = {{-1, 43281}, {11, 43281}};
}

int main() {
    if (int failed = check(10, aggregate_cases, aggregate)) return failed;
    if (int failed = check(20, base_cases, aggregate_base)) return failed;
    if (int failed = check(30, constructed_cases, constructed)) return failed;
    if (int failed = check(40, delegated_cases, delegated)) return failed;
    if (int failed = check(50, allocated_cases, allocated)) return failed;
    if (int failed = check(90, placed_cases, placed)) return failed;
    if (int failed = check(60, guarded_cases, [](int* log) { guarded(log, throw_at < 0 ? 12 : throw_at); })) return failed;
    if (int failed = check(70, captured_cases, captured)) return failed;
    if (int failed = check(80, owned_cases, owned)) return failed;
    return 0;
}
