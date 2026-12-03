// #1855: a dependent qualified call in a template argument is formed again for each
// specialization; a class without the function, or whose result is not a constant, gives no
// specialization ([temp.deduct.general]/8, [expr.const]).
template <bool B> struct bc { static constexpr bool value = B; };
struct N {};
struct V { static unsigned min() { return 0; } static unsigned max() { return 1; } };
// GCC explains each substitution failure with an error at the failing call.
template <class G> int f(bc<(G::min() < G::max())>*) { return 1; } //! error[gcc]
int a() { return f<N>(nullptr); } //! error
int b() { return f<V>(nullptr); } //! error
int main() {}
