// The native side of linux_local_unwind's scenarios: the thrower, the catcher and the expected
// destruction orders. The scenarios run the same against the peer compiler's own build of them.
extern "C" void two_locals(int*);
extern "C" void nested_scopes(int*);
extern "C" void conditional_call(int*, int);
extern "C" void temporaries(int*);
extern "C" void indirect(int*, void (*)(int));
extern "C" void member(int*);
extern "C" void through_inline(int*);
extern "C" void loop(int*);
extern "C" void range_for(int*);
extern "C" void bindings(int*);
extern "C" void selection(int*, int);

namespace {
struct Failure final {
    int at;
};

int throw_at = -1;
}

extern "C" void raise_at(int at) {
    if (at == throw_at)
        throw Failure{at};
}

extern "C" void observe(const void*, int at) { raise_at(at); }

extern "C" int raise_value(int at) {
    raise_at(at);
    return 1;
}

namespace {
// The log a scenario leaves when `at` throws, or -1 if the exception did not arrive as thrown.
template <class F>
int logged(int at, F scenario) {
    throw_at = at;
    int log = 0;
    try {
        scenario(&log);
    } catch (const Failure& failure) {
        return failure.at == at ? log : -1;
    } catch (...) {
        return -1;
    }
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

constexpr Case two_locals_cases[] = {{-1, 21}, {1, 21}};
constexpr Case nested_cases[] = {{-1, 231}, {2, 21}, {3, 231}};
constexpr Case conditional_cases[] = {{-1, 1}, {4, 1}};
constexpr Case temporaries_cases[] = {{-1, 132}, {4, 1}, {5, 132}, {6, 132}};
constexpr Case indirect_cases[] = {{-1, 1}, {7, 1}};
constexpr Case member_cases[] = {{-1, 31}, {8, 31}};
constexpr Case inline_cases[] = {{-1, 12}, {9, 12}};
constexpr Case loop_cases[] = {{-1, 2221}, {10, 21}, {11, 221}, {12, 2221}};
constexpr Case range_cases[] = {{-1, 71}, {20, 71}, {21, 71}};
constexpr Case binding_cases[] = {{-1, 2}, {22, 2}};
constexpr Case returned_cases[] = {{-1, 1}};
constexpr Case then_cases[] = {{-1, 5321}, {23, 531}, {25, 5321}};
constexpr Case else_cases[] = {{-1, 541}, {24, 51}, {25, 541}};
}

int main() {
    if (int failed = check(10, two_locals_cases, two_locals)) return failed;
    if (int failed = check(20, nested_cases, nested_scopes)) return failed;
    if (int failed = check(30, conditional_cases, [](int* log) { conditional_call(log, throw_at < 0 ? 0 : throw_at); }))
        return failed;
    if (int failed = check(40, temporaries_cases, temporaries)) return failed;
    if (int failed = check(50, indirect_cases, [](int* log) { indirect(log, raise_at); })) return failed;
    if (int failed = check(60, member_cases, member)) return failed;
    if (int failed = check(70, inline_cases, through_inline)) return failed;
    if (int failed = check(80, loop_cases, loop)) return failed;
    if (int failed = check(90, range_cases, range_for)) return failed;
    if (int failed = check(100, binding_cases, bindings)) return failed;
    if (int failed = check(110, returned_cases, [](int* log) { selection(log, 0); })) return failed;
    if (int failed = check(120, then_cases, [](int* log) { selection(log, 1); })) return failed;
    if (int failed = check(130, else_cases, [](int* log) { selection(log, -1); })) return failed;
    return 0;
}
