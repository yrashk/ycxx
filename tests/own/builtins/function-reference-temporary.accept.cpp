// #3715, [dcl.init.ref]/5: a reference to function binds a function lvalue directly, so it never
// binds a temporary; `std::thread t(f)` asks this of `void (&)()`. Nor does a reference to array
// bound to an array glvalue: directly when reference-compatible, else not at all
// (`std::pmr` asks it of `const char (&)[2]`). An array prvalue source is
// docs/compatibility.toml `reference-temporary-array-prvalue`.
using F = void();
using G = void() noexcept;
static_assert(!__reference_constructs_from_temporary(F&, F&));
static_assert(!__reference_constructs_from_temporary(F&, F&&));
static_assert(!__reference_constructs_from_temporary(F&&, F&));
static_assert(!__reference_constructs_from_temporary(F&, F));
static_assert(!__reference_constructs_from_temporary(F&, G&));
static_assert(!__reference_constructs_from_temporary(G&, F&));
static_assert(!__reference_constructs_from_temporary(int (&)(int), F&));
static_assert(!__reference_converts_from_temporary(F&, F&));
static_assert(!__reference_converts_from_temporary(F&&, F));

using A = int[2];
static_assert(!__reference_constructs_from_temporary(const char (&)[2], const char (&)[2]));
static_assert(!__reference_constructs_from_temporary(const A&, A&));
static_assert(!__reference_constructs_from_temporary(const A&, A&&));
static_assert(!__reference_constructs_from_temporary(A&&, A&));
static_assert(!__reference_constructs_from_temporary(A&, const A&));
static_assert(!__reference_constructs_from_temporary(const long (&)[2], A&));
static_assert(!__reference_constructs_from_temporary(const int (&)[], A&));
static_assert(!__reference_converts_from_temporary(const A&, A&));
int main() {}
