// #1598: [over.over]/1, [dcl.type.decltype]/1, [temp.arg.explicit]/4:
// decltype of an overloaded function template-id naming multiple viable specializations is ill-formed.

template <class T>
long f(T);
template <class T>
int f(T);

using A = decltype(f<char>);  //! error
using B = decltype((f<char>));  //! error
using C = decltype(&f<char>);  //! error

// Even when one template is more constrained, decltype does not perform [over.over]/6 tie-breaking.
template <class T>
concept Any = true;

template <class T>
  requires Any<T>
long constrained(T);
template <class T>
long constrained(T);

using D = decltype(constrained<char>);  //! error

// Overloaded non-template functions and unspecialized templates without explicit args.
void plain(int);
void plain(double);
using E = decltype(plain);  //! error

template <class T>
void single_tmpl(T);
using F = decltype(single_tmpl);  //! error

// Overloaded static member function templates.
struct S {
  template <class T>
  static long m(T);
  template <class T>
  static int m(T);
};
using G = decltype(S::m<char>);  //! error
using H = decltype(&S::m<char>);  //! error

// Deleted selected specialization.
template <class T>
long del(T) = delete;
using I = decltype(del<char>);  //! error
