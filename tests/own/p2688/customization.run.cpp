// STDOUT-CHECKS: customized-values declaration-matching
// P2688R6 §2.2, §9.1 and the post "Pattern Matching for C++29" (custom RTTI): user
// specializations of `std::alternative_traits` for an expected-like type with named states, and
// for a class hierarchy with a kind enumeration.
// FLAGS: -fproposal=p2688r6
// XFAIL: ycxx needs reflection and expansion statements (#1924)
// XFAIL: clang Clang 23 has no reflection (<meta>), which the paper's alternative_traits protocol uses
// STDOUT: use:42 report:oops value:a error:b
// STDOUT: function:f variable:v class:C
#include <cstdio>
#include <meta>
#include <string>
#include <utility>

namespace my {
template <class T, class E>
class Result {
public:
  static Result ok(T t) { return Result(true, std::move(t), E()); }
  static Result fail(E e) { return Result(false, T(), std::move(e)); }
  bool has_value() const { return ok_; }
  const T& value() const& { return t_; }
  T&& value() && { return std::move(t_); }
  const E& error() const& { return e_; }
  E&& error() && { return std::move(e_); }

private:
  Result(bool ok, T t, E e) : ok_(ok), t_(std::move(t)), e_(std::move(e)) {}
  bool ok_;
  T t_;
  E e_;
};
}  // namespace my

template <class T, class E>
struct std::alternative_traits<my::Result<T, E>> {
  static constexpr std::alternative_info alternatives[] = {^^T, ^^E};
  static constexpr bool has_residual_states = false;
  enum class state : bool { value, error };
  static constexpr state index(const my::Result<T, E>& result) noexcept {
    return result.has_value() ? state::value : state::error;
  }
  template <state State, class Self>
  static constexpr decltype(auto) get(Self&& self) {
    if constexpr (State == state::value)
      return std::forward<Self>(self).value();
    else
      return std::forward<Self>(self).error();
  }
};

// A hierarchy with its own RTTI, opted in by listing its concrete classes.
struct Decl {
  enum Kind { Function, Var, Class } kind;
  std::string name;
};
struct FunctionDecl : Decl {};
struct VarDecl : Decl {};
struct ClassDecl : Decl {};

template <>
struct std::alternative_traits<Decl> {
  static constexpr std::alternative_info alternatives[] = {^^const FunctionDecl&, ^^const VarDecl&, ^^const ClassDecl&};
  static constexpr bool has_residual_states = false;
  static constexpr std::size_t index(const Decl& d) noexcept { return d.kind; }
  template <std::size_t I>
  static constexpr decltype(auto) get(const Decl& d) {
    if constexpr (I == 0) return static_cast<const FunctionDecl&>(d);
    else if constexpr (I == 1) return static_cast<const VarDecl&>(d);
    else return static_cast<const ClassDecl&>(d);
  }
};

void use(const char* what, const Decl* d) { std::printf("%s:%s ", what, d->name.c_str()); }

int main() {
  for (auto r : {my::Result<int, std::string>::ok(42), my::Result<int, std::string>::fail("oops")}) {
    match (r) {
      case { int v } => std::printf("use:%d ", v);
      case { const std::string& e } => std::printf("report:%s ", e.c_str());
    }
  }
  using R = my::Result<std::string, std::string>;
  for (auto file : {R::ok("a"), R::fail("b")}) {
    match (file) {
      case { .value: const auto& contents } => std::printf("value:%s ", contents.c_str());
      case { .error: const auto& message } => std::printf("error:%s\n", message.c_str());
    }
  }
  FunctionDecl f;
  f.kind = Decl::Function;
  f.name = "f";
  VarDecl v;
  v.kind = Decl::Var;
  v.name = "v";
  ClassDecl c;
  c.kind = Decl::Class;
  c.name = "C";
  for (const Decl* D : {static_cast<const Decl*>(&f), static_cast<const Decl*>(&v), static_cast<const Decl*>(&c)}) {
    match (*D) {
      case { const FunctionDecl& FD } => use("function", &FD);
      case { const VarDecl& VD } => use("variable", &VD);
      case { const ClassDecl& } => std::printf("class:%s\n", D->name.c_str());
    }
  }
}
