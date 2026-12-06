// CHECKS: value type injected function indirect static default signature lambda own outside-1
// CHECKS: outside-13 member-template plain-get dependent dependent-type param via explicit
#include "../coverage-checks.h"
// #800: in a class template, and in a definition of its member outside it, the class's scope
// with its nondependent bases is searched before the template parameter scope, so a member of a
// nondependent base (or of the class, outside its definition) hides a template parameter of the
// same name ([temp.local]/7). A member template's own parameters, a dependent base's members and
// a non-template class's member templates are not affected. Each check agrees with Clang and GCC.
// EXIT: 0
struct Bs { static constexpr int I = 1; };
struct Bt { using T = int; };
struct Bf { static int I() { return 3; } };
struct B { static constexpr int v = 7; };
struct Mid : Bs {};

// The issue's example: a value member of the base hides a non-type parameter.
template<bool I> struct Value : Bs { static int get() { return I; } };
// A type member hides a type parameter, in a body and in a member's declaration.
template<class T> struct Type : Bt { static int get() { return sizeof(T); } T x; };
// The base's injected-class-name hides a type parameter.
template<class B> struct Injected : ::B { static int get() { return B::v; } };
// A member function of the base.
template<int I> struct Function : Bf { static int get() { return I(); } };
// A member of an indirect nondependent base.
template<bool I> struct Indirect : Mid { static int get() { return I; } };
// In the class's own declarations: a static member's initializer, a default member initializer,
// a return type.
template<bool I> struct Static : Bs { static constexpr int v = I; };
template<bool I> struct Default : Bs { int x = I; };
template<bool I> struct Signature : Bs { static decltype(I) g() { return 7; } };
// In a lambda in a member function.
template<bool I> struct Lambda : Bs { static int get() { return [](int x) { return x + I; }(10); } };
// Outside the class: a member of the class itself, and of its base, hides the parameter of the
// definition's head; a member template's own parameter is still found.
template<class T> struct Own { using U = int; static int f(); };
template<class U> int Own<U>::f() { return sizeof(U); }
template<bool I> struct Outside : Bs { static int get(); template<int J> static int g(); };
template<bool I> int Outside<I>::get() { return I; }
template<bool I> template<int J> int Outside<I>::g() { return I * 10 + J; }
template<class T> struct Param : Bt { static int f(T); };
template<class T> int Param<T>::f(T x) { return sizeof(x); }
// A base reached through a nondependent specialization, whose own base was dependent in its pattern.
template<class U> struct Through : U {};
template<class T> struct Via : Through<Bt> { static int get() { return sizeof(T); } T x; };

// Not hidden: a member template's own parameter, inside the class or a non-template class.
template<class T> struct MemberTemplate : Bs { template<int I> static int get() { return I; } };
struct Plain : Bs { template<int I> static int get() { return I; } };
// An explicit specialization has no template-head: its member template's parameter is found first.
template<class T> struct Explicit {};
template<> struct Explicit<int> { static constexpr int I = 1; template<int I> static int get() { return I; } };
// Not hidden: a dependent base is not searched ([temp.dep.general]).
template<int> struct DepI { static constexpr int I = 9; };
template<class T> struct DepT { static constexpr int I = 9; };
template<int I> struct Dependent : DepI<I> { static int get() { return I; } };
template<class T, int I> struct DependentType : DepT<T> { static int get() { return I; } };

using Coverage = ycxx_test::Checks<19>;

static int exercise(Coverage& checks) {
  checks.fail_if("value", (Value<false>::get() != 1) ? true : false);
  checks.fail_if("type", (Type<char>::get() != sizeof(int) || sizeof(Type<char>) != sizeof(int)) ? true : false);
  checks.fail_if("injected", (Injected<int>::get() != 7) ? true : false);
  checks.fail_if("function", (Function<0>::get() != 3) ? true : false);
  checks.fail_if("indirect", (Indirect<false>::get() != 1) ? true : false);
  checks.fail_if("static", (Static<false>::v != 1) ? true : false);
  checks.fail_if("default", (Default<false>{}.x != 1) ? true : false);
  checks.fail_if("signature", (Signature<false>::g() != 7) ? true : false);
  checks.fail_if("lambda", (Lambda<false>::get() != 11) ? true : false);
  checks.fail_if("own", (Own<char>::f() != sizeof(int)) ? true : false);
  checks.fail_if("outside-1", (Outside<false>::get() != 1) ? true : false);
  checks.fail_if("outside-13", (Outside<false>::g<3>() != 13) ? true : false);
  checks.fail_if("member-template", (MemberTemplate<int>::get<5>() != 5) ? true : false);
  checks.fail_if("plain-get", (Plain::get<5>() != 5) ? true : false);
  checks.fail_if("dependent", (Dependent<3>::get() != 3) ? true : false);
  checks.fail_if("dependent-type", (DependentType<int, 3>::get() != 3) ? true : false);
  checks.fail_if("param", (Param<char>::f(0) != sizeof(int)) ? true : false);
  checks.fail_if("via", (Via<char>::get() != sizeof(int) || sizeof(Via<char>) != sizeof(int)) ? true : false);
  checks.fail_if("explicit", (Explicit<int>::get<5>() != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
