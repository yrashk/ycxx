// An unqualified name that ordinary lookup finds nothing or only functions for is a template-name
// before `<`, so argument-dependent lookup finds the function template of `h<int>(n::S{})`
// ([temp.names]/3, P0846R0, [basic.lookup.argdep]/1) (#1766).
namespace n {
struct S {};
template <class T> int h(S) { return 1; }
template <int I> int get(S) { return I; }
template <class T> struct box {};
template <class T> int take(box<T>) { return 3; }
// A hidden friend template, found only through its class ([basic.lookup.argdep]/4).
struct Locale {
  template <class F> friend int has(const Locale&) { return 5; }
};
}  // namespace n

// Ordinary lookup finds a non-template function: the template-id still names what argument-
// dependent lookup adds, and the non-template is not a candidate ([temp.arg.explicit]).
int g(int) { return 100; }
namespace n {
template <class T> int g(S) { return 7; }
}

// Ordinary lookup finds a variable: `<` is less-than.
int v = 1;

// A dependent call, resolved at instantiation ([temp.dep.candidate]).
template <class T> int dependent(T t) { return h<int>(t) + get<2>(t); }

// A pair-like concept in the manner of std::ranges' subrange constraints.
template <class T>
concept first_gettable = requires(T t) { get<0>(t); };

int main() {
  if (h<int>(n::S{}) != 1) return 1;
  if (get<4>(n::S{}) != 4) return 2;
  if (take<int>(n::box<int>{}) != 3) return 3;
  if (has<char>(n::Locale{}) != 5) return 4;
  if (g<long>(n::S{}) != 7) return 5;
  if (dependent(n::S{}) != 3) return 6;
  if (!first_gettable<n::S> || first_gettable<int>) return 7;
  int w = 2;
  if (!(v < 2) || !(v < w)) return 8;
  return 0;
}
