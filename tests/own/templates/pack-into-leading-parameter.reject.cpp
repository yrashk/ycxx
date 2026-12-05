// #2577: arguments with a pack expansion for a parameter that is not a pack are matched to the
// parameters once the expansion is substituted ([temp.arg.general]/4, [temp.variadic]/5): too few
// or too many then make the template-id invalid. An argument before the expansion has its
// parameter's kind already.
template <class F, class... Vs> struct cpv {};
template <class A, class B> struct two {};
template <class... Vs> using fine = two<Vs...>; fine<int, long> f;
template <class... Vs> using none = cpv<Vs...>; none<> n; //! error
template <class... Vs> using short_ = two<Vs...>; short_<int> s; //! error
template <class... Vs> using long_ = two<Vs...>; long_<int, int, int> l; //! error
template <class... Vs> using value_first = cpv<1, Vs...>; //! error
int main() {}
