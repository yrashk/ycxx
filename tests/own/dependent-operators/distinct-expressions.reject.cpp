// #1748: two function templates whose signatures differ only in a value-dependent expression
// are distinct templates unless the expressions are equivalent ([temp.over.link]/5), so a call
// both accept is ambiguous. The redeclaration with renamed parameters is one template.
template <int V> struct ci { static constexpr int value = V; };
struct C { static constexpr int value = 3; };

template <class T> ci<(T::value + 1)> f(T);
template <class U> ci<(U::value + 1)> f(U) { return {}; }
template <class T> ci<(T::value + 2)> f(T) { return {}; }
template <class T> ci<(1 + T::value)> f(T) { return {}; }

int x = f(C{}).value;  //! error
