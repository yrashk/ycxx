// Support library for code that ycxx lowers from P2688R6 pattern matching ("Pattern Matching with
// `match` and `case`", 2026-09-22) into C++26. `ycxx cxx -fproposal=p2688r6` includes it into
// every file it lowers, and `ycxx rewrite -fproposal=p2688r6` writes an include of it into every
// file it rewrites. `ycxx rewrite --print-support-dir` names the directory to add with `-I` when
// another compiler builds the rewritten sources. docs/design/p2688-match.md describes the
// lowering. Everything here is an implementation detail of the lowering except
// `alternative_traits` and `alternative_info`, which the paper proposes as `std::` names and
// which the rewriter maps to this namespace.
//
// The paper's description of the closed protocol needs reflection (`std::meta::info`). The
// specializations for pointers and the standard library types below do not, so they also work
// where reflection is unavailable.
#ifndef YCXX_PROPOSALS_P2688_HPP
#define YCXX_PROPOSALS_P2688_HPP

// GCC and Clang treat this as a system header: no warnings from the library's own code.
#pragma GCC system_header

// The core needs only these headers, which every C++26 implementation ycxx targets compiles,
// ycxx itself included.
#include <compare>
#include <concepts>
#include <cstddef>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>

// The specializations for the other standard alternative types. ycxx does not compile their
// headers on every target yet (#1924), and does not need them before it has expansion
// statements, so they are left out for ycxx unless asked for.
#ifndef YCXX_P2688_STD_ADAPTERS
#if defined(__ycxx__)
#define YCXX_P2688_STD_ADAPTERS 0
#else
#define YCXX_P2688_STD_ADAPTERS 1
#endif
#endif
#if YCXX_P2688_STD_ADAPTERS
#include <any>
#include <memory>
#include <variant>
#if __has_include(<expected>)
#include <expected>
#endif
#endif

// BOOTSTRAP: ycxx's front end: the static check (array members with default member
// initializers, pack expansions in constant evaluation), polymorphic declaration patterns
// (`dynamic_cast`) and the comparison-category domains (lambdas as template arguments) are left
// out under ycxx until it implements them (#1924). Matching itself does not depend on them.
#ifndef YCXX_P2688_FULL
#if defined(__ycxx__)
#define YCXX_P2688_FULL 0
#else
#define YCXX_P2688_FULL 1
#endif
#endif

#if defined(__cpp_impl_reflection) && __has_include(<meta>)
#include <meta>
#define YCXX_P2688_REFLECTION 1
#else
#define YCXX_P2688_REFLECTION 0
#endif

namespace ycxx::p2688 {

// ---------------------------------------------------------------------------------------------
// The proposed customization point ([P2688R6] §9). The rewriter spells `std::alternative_traits`
// and `std::alternative_info` as these.

template <class T>
struct alternative_traits;

#if YCXX_P2688_REFLECTION
struct alternative_info {
  std::meta::info info;
  bool empty;
  consteval alternative_info(std::meta::info i = {}, bool e = false) : info(canonical(i)), empty(e) {}

private:
  // A reflected variable (`^^nullopt`) or enumerator stands for its value.
  static consteval std::meta::info canonical(std::meta::info i) {
    if (i == std::meta::info{}) return i;
    if (std::meta::is_variable(i) || std::meta::is_enumerator(i)) return std::meta::constant_of(i);
    return i;
  }
};
#endif

// ---------------------------------------------------------------------------------------------
// Utilities.

inline constexpr std::size_t npos = static_cast<std::size_t>(-1);

template <auto...>
inline constexpr bool always_false = false;

// The projection of a state whose declared type is `void`: `{ void }` matches it.
struct void_value {};

// A non-void selection that matches nothing terminates ([P2688R6] §11.2): a throw out of a
// noexcept function calls std::terminate ([except.terminate]) without needing <exception>.
[[noreturn]] inline void unmatched() noexcept {
#if defined(__cpp_exceptions)
  throw 0;
#else
  __builtin_trap();
#endif
}

// A fixed-size array that works as the range of an expansion statement, without <array>.
template <class T, std::size_t N>
struct carray {
  T items[N == 0 ? 1 : N]{};
  constexpr T& operator[](std::size_t i) { return items[i]; }
  constexpr const T& operator[](std::size_t i) const { return items[i]; }
  constexpr const T* begin() const { return items; }
  constexpr const T* end() const { return items + N; }
  constexpr T* data() { return items; }
  constexpr const T* data() const { return items; }
  static constexpr std::size_t size() { return N; }
  constexpr void fill(const T& v) {
    for (std::size_t i = 0; i < N; ++i) items[i] = v;
  }
};

template <class Like, class T>
constexpr auto&& forward_like(T&& t) noexcept {
  using U = std::remove_reference_t<T>;
  using L = std::remove_reference_t<Like>;
  using C = std::conditional_t<std::is_const_v<L>, const U, U>;
  if constexpr (std::is_lvalue_reference_v<Like>) return static_cast<C&>(t);
  else return static_cast<C&&>(t);
}

template <class From, class To>
using copy_cv_t = std::conditional_t<
    std::is_const_v<From>,
    std::conditional_t<std::is_volatile_v<From>, const volatile To, const To>,
    std::conditional_t<std::is_volatile_v<From>, volatile To, To>>;

// A subject `v` declared `auto&& v = E;` is forwarded as `static_cast<decltype(v)&&>(v)`.
// Decomposition elements are forwarded with `element`: a structured binding is an lvalue, and
// `decltype` names the referenced type ([P2688R6] §13.6).
template <class Whole, class Elem, class E>
constexpr decltype(auto) element(E& e) noexcept {
  if constexpr (std::is_reference_v<Elem>) return static_cast<Elem>(e);
  else return p2688::forward_like<Whole>(e);
}

// ---------------------------------------------------------------------------------------------
// Declaration patterns ([P2688R6] §6.3, §7). `S` is the subject's `decltype(v)`: a reference
// type that carries its value category, or `void_value` for a `void` projection.

namespace detail {

template <class T>
struct no_noexcept {
  using type = T;
};
template <class R, class... A>
struct no_noexcept<R(A...) noexcept> {
  using type = R(A...);
};
template <class R, class... A>
struct no_noexcept<R(A..., ...) noexcept> {
  using type = R(A..., ...);
};

// The type with every cv-qualifier and every function type's `noexcept` removed: two types with
// the same skeleton are similar up to function pointer conversions ([conv.qual], [conv.fctptr]).
template <class T>
struct skeleton {
  using type = typename no_noexcept<T>::type;
};
template <class T>
using skeleton_t = typename skeleton<std::remove_cv_t<T>>::type;
template <class T>
struct skeleton<T*> {
  using type = skeleton_t<T>*;
};
template <class T, class C>
struct skeleton<T C::*> {
  using type = skeleton_t<T> C::*;
};
template <class T, std::size_t N>
struct skeleton<T[N]> {
  using type = skeleton_t<T>[N];
};
template <class T>
struct skeleton<T[]> {
  using type = skeleton_t<T>[];
};

template <class T>
constexpr bool pointerish = std::is_pointer_v<T> || std::is_member_pointer_v<T>;

// An Exact Match standard conversion sequence from an expression of type `Src` to `T`
// ([over.ics.scs]): identity, lvalue transformations, qualification adjustment and function
// pointer conversion.
template <class Src, class T>
consteval bool exact_value_conversion() {
  using S = std::remove_cv_t<Src>;
  using D = std::remove_cv_t<T>;
  if constexpr (std::is_same_v<S, D>) return true;
  else if constexpr (std::is_array_v<S>) {
    if constexpr (std::is_pointer_v<D>) return exact_value_conversion<std::remove_extent_t<S>*, D>();
    else return false;
  } else if constexpr (std::is_function_v<S>) {
    if constexpr (std::is_pointer_v<D> && std::is_function_v<std::remove_pointer_t<D>>)
      return std::is_convertible_v<S*, D>;
    else return false;
  } else if constexpr (pointerish<S> && pointerish<D>) {
    return std::is_same_v<skeleton_t<S>, skeleton_t<D>> && std::is_convertible_v<S, D>;
  } else return false;
}

// Whether a reference to `U` can bind directly to an object of type `Src`: the same type up to
// qualification, or a base class subobject ([dcl.init.ref]).
template <class U, class Src>
consteval bool reference_compatible() {
  using UU = std::remove_cv_t<U>;
  using SS = std::remove_cv_t<Src>;
  if constexpr (std::is_function_v<UU> || std::is_function_v<SS>)
    return std::is_function_v<UU> && std::is_function_v<SS> && std::is_same_v<skeleton_t<UU>, skeleton_t<SS>> &&
           std::is_convertible_v<SS*, UU*>;
  else if constexpr (std::is_same_v<UU, SS> || (std::is_class_v<UU> && std::is_class_v<SS> && std::is_base_of_v<UU, SS>))
    return std::is_convertible_v<Src*, U*>;
  else return false;
}

template <class T, class S>
consteval bool decl_static() {
  if constexpr (std::is_same_v<std::remove_cvref_t<S>, void_value>) return std::is_void_v<std::remove_cv_t<T>>;
  else if constexpr (std::is_void_v<std::remove_cv_t<T>>) return false;
  else {
    using Src = std::remove_reference_t<S>;
    constexpr bool lvalue = std::is_lvalue_reference_v<S>;
    if constexpr (std::is_lvalue_reference_v<T>) {
      using U = std::remove_reference_t<T>;
      if constexpr (!reference_compatible<U, Src>()) return false;
      else if constexpr (lvalue || std::is_function_v<U>) return true;
      else return std::is_const_v<U> && !std::is_volatile_v<U>;
    } else if constexpr (std::is_rvalue_reference_v<T>) {
      return !lvalue && reference_compatible<std::remove_reference_t<T>, Src>();
    } else return exact_value_conversion<Src, T>();
  }
}

template <class T, class S>
using poly_target_t = std::conditional_t<std::is_reference_v<T>, std::remove_reference_t<T>,
                                         copy_cv_t<std::remove_reference_t<S>, std::remove_cv_t<T>>>;

template <class T, class S>
consteval bool decl_poly() {
  if constexpr (std::is_same_v<std::remove_cvref_t<S>, void_value> || std::is_void_v<std::remove_cv_t<T>>) return false;
  else {
    using Src = std::remove_reference_t<S>;
    using X = std::remove_cvref_t<T>;
    if constexpr (!std::is_class_v<X> || !std::is_class_v<std::remove_cv_t<Src>>) return false;
    else if constexpr (!std::is_polymorphic_v<std::remove_cv_t<Src>> || std::is_same_v<X, std::remove_cv_t<Src>>) return false;
    else {
      constexpr bool lvalue = std::is_lvalue_reference_v<S>;
      using U = std::remove_reference_t<T>;
      if constexpr (std::is_lvalue_reference_v<T> && !lvalue && !(std::is_const_v<U> && !std::is_volatile_v<U>)) return false;
      else if constexpr (std::is_rvalue_reference_v<T> && lvalue) return false;
#if YCXX_P2688_FULL
      else return requires(Src* p) { dynamic_cast<poly_target_t<T, S>*>(p); };
#else
      else return false;
#endif
    }
  }
}

}  // namespace detail

// Static declaration matching applies; or else a runtime polymorphic cast does ([P2688R6] §7.1).
template <class T, class S>
inline constexpr bool decl_static = detail::decl_static<T, S>();
template <class T, class S>
inline constexpr bool decl_poly = !decl_static<T, S> && detail::decl_poly<T, S>();
template <class T, class S>
inline constexpr bool decl_viable = decl_static<T, S> || decl_poly<T, S>;

// The checked cast of a polymorphic declaration pattern: null when it does not match.
template <class T, class S>
constexpr detail::poly_target_t<T, S>* poly_cast(std::remove_reference_t<S>& s) noexcept {
#if YCXX_P2688_FULL
  return dynamic_cast<detail::poly_target_t<T, S>*>(std::addressof(s));
#else
  (void)s;
  return nullptr;
#endif
}

// A guarded case must not move from its subject before its guard succeeds ([P2688R6] §12.2).
template <class T, class S>
inline constexpr bool guarded_init_ok =
    std::is_reference_v<T> || std::is_lvalue_reference_v<S> || std::is_trivially_move_constructible_v<std::remove_cv_t<T>> ||
    !std::is_class_v<std::remove_cv_t<T>>;

// The object a viable declaration pattern binds: the subject itself, or the result of the
// polymorphic cast; null when the cast fails. The declaration is initialized from
// `forward_like<S>(*p)`. `Guarded`: the case has a guard.
template <class T, class S, bool Guarded = false>
constexpr auto decl_ptr(std::remove_reference_t<S>& s) noexcept {
  static_assert(!Guarded || guarded_init_ok<T, S>, "a guarded declaration pattern must not move from its subject");
  if constexpr (decl_static<T, S>) return std::addressof(s);
  else return poly_cast<T, S>(s);
}

// An omitted-name declaration pattern checks its initialization without performing it.
template <class T, class S>
inline constexpr bool omitted_init_ok = [] {
  if constexpr (std::is_void_v<std::remove_cv_t<T>> || std::is_reference_v<T>) return true;
  else if constexpr (decl_static<T, S>) return std::is_convertible_v<S, T>;
  else return std::is_convertible_v<copy_cv_t<std::remove_reference_t<S>, std::remove_cv_t<T>>&&, T>;
}();

// Whether an omitted-name declaration pattern of type T matches `s`: false when it does not
// apply to S at all.
template <class T, class S>
constexpr bool decl_is(std::remove_reference_t<S>& s) noexcept {
  if constexpr (!decl_viable<T, S>) return false;
  else {
    static_assert(omitted_init_ok<T, S>, "the declaration pattern's initialization is ill-formed");
    return decl_ptr<T, S>(s) != nullptr;
  }
}

// A placeholder declaration (`auto&& x`, `std::integral auto x`) applies when the declaration
// `F` (a lambda with that parameter) accepts the subject: deduction and constraints succeed.
template <class F, class S>
inline constexpr bool placeholder_viable =
    !std::is_same_v<std::remove_cvref_t<S>, void_value> && std::is_invocable_v<F, S>;

// The common placeholder declarations, deduced by the library: `auto`, `auto&`, `const auto&`,
// `auto&&`, `auto*` and `const auto*` ([dcl.type.auto.deduct]). `deduced_t` is the type that
// replaces `auto`, and a type-constraint is checked against it. (Clang 23 cannot deduce a
// generic lambda's parameter inside an expansion statement, which rules out
// `placeholder_viable` there.)
enum class pform : unsigned char { value, lref, clref, rref, ptr, cptr };

namespace detail {
template <pform F, class S>
struct deduce {
  static constexpr bool ok = false;
  using type = void;
};
template <class S>
struct deduce<pform::value, S> {
  static constexpr bool ok = true;
  using type = std::decay_t<std::remove_reference_t<S>>;
};
template <class S>
struct deduce<pform::lref, S> {
  static constexpr bool ok = std::is_lvalue_reference_v<S> || std::is_function_v<std::remove_reference_t<S>>;
  using type = std::remove_reference_t<S>;
};
template <class S>
struct deduce<pform::clref, S> {
  static constexpr bool ok = !std::is_volatile_v<std::remove_reference_t<S>>;
  using type = std::remove_cvref_t<S>;
};
template <class S>
struct deduce<pform::rref, S> {
  static constexpr bool ok = true;
  using type = std::conditional_t<std::is_lvalue_reference_v<S>, S, std::remove_reference_t<S>>;
};
template <class S>
struct deduce<pform::ptr, S> {
  static constexpr bool ok = std::is_pointer_v<std::decay_t<std::remove_reference_t<S>>>;
  using type = std::remove_pointer_t<std::decay_t<std::remove_reference_t<S>>>;
};
template <class S>
struct deduce<pform::cptr, S> {
  static constexpr bool ok = std::is_pointer_v<std::decay_t<std::remove_reference_t<S>>>;
  using type = std::remove_const_t<std::remove_pointer_t<std::decay_t<std::remove_reference_t<S>>>>;
};
}  // namespace detail

template <pform F, class S>
inline constexpr bool deducible = !std::is_same_v<std::remove_cvref_t<S>, void_value> && detail::deduce<F, S>::ok;
template <pform F, class S>
using deduced_t = typename detail::deduce<F, S>::type;


// ---------------------------------------------------------------------------------------------
// Alternative types ([P2688R6] §8, §9). A closed model describes the states of a type: their
// kinds, declared types and canonical values, the active state, and the projections.

enum class state_kind : unsigned char { projectable, empty, value, anonymous };

template <class T>
struct closed_model {
  static constexpr bool closed = false;
};

namespace detail {

// The discriminator value of state `I`, and the state of a discriminator value.
template <class D>
constexpr D state_value(std::size_t i) {
  if constexpr (std::is_integral_v<D>) return static_cast<D>(i);
  else if constexpr (std::is_enum_v<D>) return static_cast<D>(static_cast<std::underlying_type_t<D>>(i));
  else return D{i};
}

template <class D, std::size_t N, class V>
constexpr std::size_t state_of(const V& v) {
  if constexpr (std::is_integral_v<V>) return static_cast<std::size_t>(v);
  else if constexpr (std::is_enum_v<V> && std::is_same_v<V, D>) return static_cast<std::size_t>(std::to_underlying(v));
  else {
    for (std::size_t i = 0; i < N; ++i)
      if (state_value<D>(i) == v) return i;
    return npos;
  }
}

template <class T>
struct nullable_model {
  static constexpr bool closed = true;
  static constexpr std::size_t size = 2;
  static constexpr bool residual = false;
  static constexpr state_kind kinds[2] = {state_kind::value, state_kind::projectable};
  static constexpr bool empties[2] = {true, false};
  enum class state : bool { null = false, value = true };
  using discriminator = state;
};

}  // namespace detail

template <class T>
struct closed_model<T*> : detail::nullable_model<T> {
  template <std::size_t I>
  using type = std::conditional_t<I == 0, std::nullptr_t, T>;
  template <std::size_t I>
  static constexpr auto value() {
    return nullptr;
  }
  static constexpr std::size_t index(T* const& p) noexcept { return p ? 1 : 0; }
  template <std::size_t I, class S>
  static constexpr decltype(auto) get(S&& s) noexcept {
    if constexpr (std::is_void_v<T>) return void_value{};
    else return *s;
  }
};

#if YCXX_P2688_STD_ADAPTERS
template <class T, class D>
struct closed_model<std::unique_ptr<T, D>> : detail::nullable_model<T> {
  template <std::size_t I>
  using type = std::conditional_t<I == 0, std::nullptr_t, T>;
  template <std::size_t I>
  static constexpr auto value() {
    return nullptr;
  }
  static constexpr std::size_t index(const std::unique_ptr<T, D>& p) noexcept { return p ? 1 : 0; }
  template <std::size_t I, class S>
  static constexpr decltype(auto) get(S&& s) noexcept {
    return *s;
  }
};

template <class T>
struct closed_model<std::shared_ptr<T>> : detail::nullable_model<T> {
  template <std::size_t I>
  using type = std::conditional_t<I == 0, std::nullptr_t, T>;
  template <std::size_t I>
  static constexpr auto value() {
    return nullptr;
  }
  static constexpr std::size_t index(const std::shared_ptr<T>& p) noexcept { return p ? 1 : 0; }
  template <std::size_t I, class S>
  static constexpr decltype(auto) get(S&& s) noexcept {
    if constexpr (std::is_void_v<T>) return void_value{};
    else return *s;
  }
};

#endif

template <class T>
struct closed_model<std::optional<T>> {
  static constexpr bool closed = true;
  static constexpr std::size_t size = 2;
  static constexpr bool residual = false;
  static constexpr state_kind kinds[2] = {state_kind::value, state_kind::projectable};
  static constexpr bool empties[2] = {true, false};
  enum class state : bool { null = false, value = true };
  using discriminator = state;
  template <std::size_t I>
  using type = std::conditional_t<I == 0, std::nullopt_t, T>;
  template <std::size_t I>
  static constexpr auto value() {
    return std::nullopt;
  }
  static constexpr std::size_t index(const std::optional<T>& o) noexcept { return o.has_value() ? 1 : 0; }
  template <std::size_t I, class S>
  static constexpr decltype(auto) get(S&& s) noexcept {
    return *std::forward<S>(s);
  }
};

#if YCXX_P2688_STD_ADAPTERS
#if defined(__cpp_lib_expected)
template <class T, class E>
struct closed_model<std::expected<T, E>> {
  static constexpr bool closed = true;
  static constexpr std::size_t size = 2;
  static constexpr bool residual = false;
  static constexpr state_kind kinds[2] = {state_kind::projectable, state_kind::projectable};
  static constexpr bool empties[2] = {false, false};
  enum class state : bool { value = false, error = true };
  using discriminator = state;
  template <std::size_t I>
  using type = std::conditional_t<I == 0, T, E>;
  static constexpr std::size_t index(const std::expected<T, E>& e) noexcept { return e.has_value() ? 0 : 1; }
  template <std::size_t I, class S>
  static constexpr decltype(auto) get(S&& s) {
    if constexpr (I == 1) return std::forward<S>(s).error();
    else if constexpr (std::is_void_v<T>) return void_value{};
    else return *std::forward<S>(s);
  }
};
#endif

template <class... Ts>
struct closed_model<std::variant<Ts...>> {
  static constexpr bool closed = true;
  static constexpr std::size_t size = sizeof...(Ts);
  static constexpr bool residual = true;
  static constexpr carray<state_kind, sizeof...(Ts)> kinds = [] {
    carray<state_kind, sizeof...(Ts)> k{};
    k.fill(state_kind::projectable);
    return k;
  }();
  static constexpr carray<bool, sizeof...(Ts)> empties{};
  struct state {
    std::size_t value;
    template <std::size_t I>
    static constexpr std::size_t index = I;
    friend constexpr bool operator==(state, state) = default;
  };
  using discriminator = state;
  template <std::size_t I>
  using type = std::variant_alternative_t<I, std::variant<Ts...>>;
  static constexpr std::size_t index(const std::variant<Ts...>& v) noexcept { return v.index(); }
  // The language has checked the index, so the projection is unchecked ([P2688R6] §9.3). It
  // also keeps `bad_variant_access`, which some runtimes lack, out of the program.
  template <std::size_t I, class S>
  static constexpr decltype(auto) get(S&& s) noexcept {
    return p2688::forward_like<S>(*std::get_if<I>(std::addressof(s)));
  }
};

#endif

#if YCXX_P2688_FULL
// A comparison category is a closed value domain: every distinct result is a state.
namespace detail {
template <class C, auto... Vs>
struct value_domain {
  static constexpr bool closed = true;
  static constexpr std::size_t size = sizeof...(Vs);
  static constexpr bool residual = false;
  static constexpr carray<state_kind, sizeof...(Vs)> kinds = [] {
    carray<state_kind, sizeof...(Vs)> k{};
    k.fill(state_kind::value);
    return k;
  }();
  static constexpr carray<bool, sizeof...(Vs)> empties{};
  using discriminator = std::size_t;
  template <std::size_t I>
  using type = C;
  template <std::size_t I>
  static constexpr C value() {
    return carray<C, sizeof...(Vs)>{Vs()...}[I];
  }
  static constexpr std::size_t index(const C& c) noexcept {
    std::size_t i = 0;
    for (C v : {Vs()...}) {
      if (v == c) return i;
      ++i;
    }
    return npos;
  }
};
}  // namespace detail

template <>
struct closed_model<std::partial_ordering>
    : detail::value_domain<std::partial_ordering, [] { return std::partial_ordering::less; },
                           [] { return std::partial_ordering::equivalent; },
                           [] { return std::partial_ordering::greater; },
                           [] { return std::partial_ordering::unordered; }> {};
template <>
struct closed_model<std::weak_ordering>
    : detail::value_domain<std::weak_ordering, [] { return std::weak_ordering::less; },
                           [] { return std::weak_ordering::equivalent; }, [] { return std::weak_ordering::greater; }> {};
template <>
struct closed_model<std::strong_ordering>
    : detail::value_domain<std::strong_ordering, [] { return std::strong_ordering::less; },
                           [] { return std::strong_ordering::equal; }, [] { return std::strong_ordering::greater; }> {};

#endif

#if YCXX_P2688_REFLECTION
// The paper's closed protocol: a specialization of `alternative_traits` with `alternatives`.
template <class T>
  requires requires { alternative_traits<T>::alternatives; }
struct closed_model<T> {
  using traits = alternative_traits<T>;
  static constexpr bool closed = true;
  static constexpr std::size_t size = sizeof(traits::alternatives) / sizeof(traits::alternatives[0]);
  static constexpr bool residual = [] {
    if constexpr (requires { traits::has_residual_states; }) return bool(traits::has_residual_states);
    else return false;
  }();
  using discriminator = std::remove_cvref_t<decltype(traits::index(std::declval<const T&>()))>;
  static constexpr carray<state_kind, size> kinds = [] {
    carray<state_kind, size> k{};
    for (std::size_t i = 0; i < size; ++i) {
      const std::meta::info r = traits::alternatives[i].info;
      if (traits::alternatives[i].empty) k[i] = state_kind::empty;
      else if (r == std::meta::info{}) k[i] = state_kind::anonymous;
      else if (std::meta::is_type(r)) k[i] = state_kind::projectable;
      else k[i] = state_kind::value;
    }
    return k;
  }();
  static constexpr carray<bool, size> empties = [] {
    carray<bool, size> e{};
    for (std::size_t i = 0; i < size; ++i) e[i] = traits::alternatives[i].empty;
    return e;
  }();
  template <std::size_t I>
  using type = typename[:std::meta::is_type(traits::alternatives[I].info) ? traits::alternatives[I].info : ^^void:];
  template <std::size_t I>
  static constexpr auto value() {
    return [:traits::alternatives[I].info:];
  }
  static constexpr std::size_t index(const T& t) noexcept { return detail::state_of<discriminator, size>(traits::index(t)); }
  template <std::size_t I, class S>
  static constexpr decltype(auto) get(S&& s) {
    using R = decltype(traits::template get<detail::state_value<discriminator>(I)>(std::forward<S>(s)));
    if constexpr (std::is_void_v<R>) return void_value{};
    else return traits::template get<detail::state_value<discriminator>(I)>(std::forward<S>(s));
  }
};
#endif

namespace detail {
template <class S>
using model_t = closed_model<std::remove_cvref_t<S>>;
}

#if YCXX_P2688_STD_ADAPTERS
// The open protocol ([P2688R6] §9.2): `try_cast`, `try_init` and an optional `has_value`.
template <>
struct alternative_traits<std::any> {
  template <class Self, class Pointer>
  struct result {
    Pointer pointer;
    explicit operator bool() const noexcept { return pointer != nullptr; }
    decltype(auto) operator*() && noexcept { return p2688::forward_like<Self>(*pointer); }
  };
  static bool has_value(const std::any& value) noexcept { return value.has_value(); }
  template <class T, class Self>
  static auto try_cast(Self&& self) noexcept {
    auto* pointer = std::any_cast<T>(std::addressof(self));
    return result<Self, decltype(pointer)>{pointer};
  }
  template <class T, class Self>
  static auto try_init(Self&& self) noexcept {
    auto* pointer = std::any_cast<std::remove_reference_t<T>>(std::addressof(self));
    return result<Self, decltype(pointer)>{pointer};
  }
};

#endif

// 0: not an alternative type; 1: closed; 2: open.
template <class S>
inline constexpr int alt_kind = [] {
  using T = std::remove_cvref_t<S>;
  if constexpr (closed_model<T>::closed) return 1;
  else if constexpr (requires { sizeof(alternative_traits<T>); }) return 2;
  else return 0;
}();

template <class S, std::size_t I>
inline constexpr state_kind kind_of_state = detail::model_t<S>::kinds[I];
template <class S, std::size_t I>
inline constexpr bool state_empty = detail::model_t<S>::empties[I];

template <class S, std::size_t I>
inline constexpr bool state_projectable = [] {
  using M = detail::model_t<S>;
  if constexpr (M::kinds[I] == state_kind::projectable) return true;
  else if constexpr (M::kinds[I] == state_kind::anonymous && !M::empties[I])
    return requires { M::template get<I>(std::declval<S>()); };
  else return false;
}();

namespace detail {
template <class S, std::size_t I>
struct state_type_of {
  using type = typename model_t<S>::template type<I>;
};
template <class S, int K>
struct discriminator_of {
  using type = typename model_t<S>::discriminator;
};
}  // namespace detail

// The declared type of state `I`. A class template keeps it dependent on `I`.
template <class S, std::size_t I>
using state_type = typename detail::state_type_of<S, I>::type;

// The discriminator type, whose members name states (`.name`). `K` makes it dependent.
template <class S, int K = 1>
using discriminator_t = typename detail::discriminator_of<S, K>::type;

// The state of a discriminator value, such as a named selector's (`.name`, `.name<I>`).
template <class S, int K, class V>
constexpr std::size_t state_number(const V& v) {
  using M = detail::model_t<S>;
  return detail::state_of<typename M::discriminator, M::size>(v);
}

// The state a named selector designates, for the static check. F is
// `[](auto d) { return decltype(d)::type::name; }`; K makes the call dependent.
template <class S, class F, int K = 1>
constexpr std::size_t named_state_of() {
  using M = detail::model_t<S>;
  return detail::state_of<typename M::discriminator, M::size>(F{}(std::type_identity<typename M::discriminator>{}));
}

template <std::size_t I, class S>
constexpr decltype(auto) project(S&& s) {
  return detail::model_t<S>::template get<I>(std::forward<S>(s));
}

template <class S, std::size_t I>
using projection_t = decltype(project<I>(std::declval<S>()));

template <class S>
inline constexpr bool open_has_value = requires(const std::remove_cvref_t<S>& s) {
  alternative_traits<std::remove_cvref_t<S>>::has_value(s);
};

// ---------------------------------------------------------------------------------------------
// Value and predicate patterns ([P2688R6] §6.2). `F` is a captureless lambda returning the
// pattern's constant, so the constant is available at compile time and the lambda can be
// default-constructed where it is needed.

enum class value_kind : unsigned char { none, state, equal, predicate };

namespace detail {

template <class A, class B>
constexpr bool same_constant(const A& a, const B& b) {
  if constexpr (!std::is_same_v<A, B>) return false;
  else if constexpr (std::is_empty_v<A>) return true;
  else if constexpr (requires { static_cast<bool>(a == b); }) return static_cast<bool>(a == b);
  else return false;
}

// Whether state `J` of closed model `M` advertises the constant `F{}()`.
template <class M, class F, std::size_t J>
consteval unsigned long long advertised_bit() {
  if constexpr (M::kinds[J] == state_kind::value) {
    using V = std::remove_cvref_t<decltype(F{}())>;
    return same_constant(V(F{}()), M::template value<J>()) ? 1ull << J : 0;
  } else return 0;
}
template <class M, class F, std::size_t... J>
consteval unsigned long long advertised_bits(std::index_sequence<J...>) {
  return (0ull | ... | advertised_bit<M, F, J>());
}

// The states whose canonical value is `F{}()`, as a bit mask; 0 if none.
template <class S, class F>
consteval unsigned long long advertised_mask() {
  using M = model_t<S>;
  if constexpr (!M::closed) return 0;
  else return advertised_bits<M, F>(std::make_index_sequence<M::size>{});
}

}  // namespace detail

template <class S, class F>
consteval value_kind value_kind_of() {
  if constexpr (std::is_same_v<std::remove_cvref_t<S>, void_value>) return value_kind::none;
  else {
    using Src = std::remove_reference_t<S>;
    using V = decltype(F{}());
    if constexpr (detail::advertised_mask<S, F>() != 0) return value_kind::state;
    else if constexpr (requires(Src& s, V v) { static_cast<bool>(s == v); }) return value_kind::equal;
    else if constexpr (requires(Src& s, V v) { static_cast<bool>(v(s)); }) return value_kind::predicate;
    else return value_kind::none;
  }
}

template <class S, class F>
inline constexpr bool value_viable = value_kind_of<S, F>() != value_kind::none;

template <class S, class F>
constexpr bool value_test(std::remove_reference_t<S>& s, F) {
  constexpr value_kind k = value_kind_of<S, F>();
  if constexpr (k == value_kind::state) {
    constexpr unsigned long long mask = detail::advertised_mask<S, F>();
    const std::size_t a = detail::model_t<S>::index(s);
    return a < 64 && ((mask >> a) & 1) != 0;
  } else if constexpr (k == value_kind::equal) return static_cast<bool>(s == F{}());
  else if constexpr (k == value_kind::predicate) return static_cast<bool>(F{}()(s));
  else {
    static_assert(always_false<k>, "value pattern is not viable for the subject");
    return false;
  }
}

// A value or predicate pattern's test; false when it does not apply to S at all.
template <class S, class F>
constexpr bool is(std::remove_reference_t<S>& s, F f) {
  if constexpr (value_viable<S, F>) return value_test<S>(s, f);
  else return false;
}

// A bare name (`case N`) is an omitted-name declaration pattern if `N` is a type, and a value
// pattern otherwise ([P2688R6] §6.3.2, §6.2): `name<N>(0)` selects the reading.
template <class T>
struct type_name {
  using type = T;
};
template <auto V>
struct value_name {
  constexpr auto operator()() const { return V; }
};
#if !defined(__ycxx__)  // BOOTSTRAP: reference template parameters with `auto`: ycxx lacks them (#1924)
template <const auto& V>
struct ref_name {
  constexpr const auto& operator()() const { return V; }
};
#endif

template <class T>
constexpr type_name<T> name(int) {
  return {};
}
template <auto V>
constexpr value_name<V> name(int) {
  return {};
}
#if !defined(__ycxx__)
template <const auto& V>
constexpr ref_name<V> name(long) {
  return {};
}
#endif

template <class S, class N>
consteval bool name_viable_of() {
  if constexpr (requires { typename N::type; }) return decl_viable<typename N::type, S>;
  else return value_viable<S, N>;
}
template <class S, class N>
inline constexpr bool name_viable = name_viable_of<S, N>();

template <class S, class N>
constexpr bool name_test(std::remove_reference_t<S>& s, N n) {
  if constexpr (requires { typename N::type; }) {
    using T = typename N::type;
    if constexpr (decl_static<T, S>) {
      // The omitted-name declaration is checked but not performed ([P2688R6] §6.3.2).
      static_assert(std::is_void_v<std::remove_cv_t<T>> || std::is_reference_v<T> || std::is_convertible_v<S, T>,
                    "the omitted-name declaration pattern's initialization is ill-formed");
      return true;
    } else return poly_cast<T, S>(s) != nullptr;
  } else return value_test<S>(s, n);
}

// A bare name's test; false when it does not apply to S at all.
template <class S, class N>
constexpr bool name_is(std::remove_reference_t<S>& s, N n) {
  if constexpr (name_viable<S, N>) return name_test<S>(s, n);
  else return false;
}

// ---------------------------------------------------------------------------------------------
// Alternative patterns ([P2688R6] §8): `template for (constexpr auto I : alternatives<S, Sel>)`
// runs over the alternatives that the selector `Sel` can match: the states of a closed type, or
// the single projection of an open type. `alternative<I, Sel>(s)` is then true when `s` is in that
// alternative, and `*` of it is the projection.

#if YCXX_P2688_FULL  // BOOTSTRAP: alternative patterns need expansion statements, which ycxx lacks (#1924)
struct project_all {};       // `{ P }`
template <class T>
struct project_as {};        // `{ T x }`: on an open type, try_init<T>
template <class T>
struct project_type {};      // `{ T: P }`: on an open type, try_cast<T>
template <auto V>
struct project_named {};     // `{ .name: P }`
template <auto V>
struct select_named {};      // `{ .name }`
struct select_empty {};      // `{}`

// A structured binding of `alternatives` binds references to these objects, which have static
// storage duration, so the expansion's `constexpr` declarations are constant expressions.
template <class T, T V>
inline constexpr std::integral_constant<T, V> constant{};

template <std::size_t... I>
struct ilist {};
template <std::size_t J, std::size_t... I>
constexpr const std::integral_constant<std::size_t, carray<std::size_t, sizeof...(I)>{I...}[J]>& get(ilist<I...>) noexcept {
  return constant<std::size_t, carray<std::size_t, sizeof...(I)>{I...}[J]>;
}

namespace detail {
// What a selector asks: 0 every projection, 1 one type (`type`), 2 a named state with its
// projection (`value`), 3 a named state, 4 the empty states. `open` says whether an open type
// can answer it.
template <class Sel>
struct selector {
  static constexpr int kind = 0;
  static constexpr bool open = false;
};
template <class T>
struct selector<project_as<T>> {
  static constexpr int kind = 0;
  static constexpr bool open = true;
  using type = T;
};
template <class T>
struct selector<project_type<T>> {
  static constexpr int kind = 1;
  static constexpr bool open = true;
  using type = T;
};
template <auto V>
struct selector<project_named<V>> {
  static constexpr int kind = 2;
  static constexpr bool open = false;
  static constexpr auto value = V;
};
template <auto V>
struct selector<select_named<V>> {
  static constexpr int kind = 3;
  static constexpr bool open = false;
  static constexpr auto value = V;
};
template <>
struct selector<select_empty> {
  static constexpr int kind = 4;
  static constexpr bool open = true;
};

template <class S, class Sel, std::size_t I>
consteval bool selects() {
  using M = model_t<S>;
  using X = selector<Sel>;
  if constexpr (X::kind == 4) return M::empties[I];
  else if constexpr (X::kind == 3) return state_number<S, 1>(X::value) == I;
  else if constexpr (!state_projectable<S, I>) return false;
  else if constexpr (X::kind == 1) return std::is_same_v<state_type<S, I>, typename X::type>;
  else if constexpr (X::kind == 2) return state_number<S, 1>(X::value) == I;
  else if constexpr (requires { typename X::type; }) return decl_viable<typename X::type, projection_t<S, I>>;
  else return true;
}

template <class S, class Sel, std::size_t... I>
consteval bool selects_at(std::size_t i, std::index_sequence<I...>) {
  return (false || ... || (I == i && selects<S, Sel, I>()));
}
// The J-th state that Sel selects.
template <class S, class Sel, std::size_t J>
consteval std::size_t selected_state() {
  std::size_t k = 0;
  for (std::size_t i = 0;; ++i)
    if (selects_at<S, Sel>(i, std::make_index_sequence<model_t<S>::size>{}) && k++ == J) return i;
}
template <class S, class Sel, std::size_t... J>
consteval auto pick(std::index_sequence<J...>) {
  return ilist<selected_state<S, Sel, J>()...>{};
}

template <class S, class Sel, std::size_t... I>
consteval auto selected(std::index_sequence<I...>) {
  constexpr std::size_t n = (0 + ... + (selects<S, Sel, I>() ? 1 : 0));
  return pick<S, Sel>(std::make_index_sequence<n>{});
}

template <class S, class Sel>
consteval auto alternatives_of() {
  if constexpr (alt_kind<S> == 1) return selected<S, Sel>(std::make_index_sequence<model_t<S>::size>{});
  else if constexpr (alt_kind<S> == 2 && selector<Sel>::open) {
    using U = std::remove_cvref_t<S>;
    if constexpr (std::is_same_v<Sel, select_empty>) {
      if constexpr (open_has_value<S>) return ilist<0>{};
      else return ilist<>{};
    } else if constexpr (selector<Sel>::kind == 0) {
      // `{ T x }` only where the declaration applies to what try_init gives.
      using T = typename selector<Sel>::type;
      using R = decltype(alternative_traits<U>::template try_init<T>(std::declval<S>()));
      if constexpr (decl_viable<T, decltype(*std::declval<R>())>) return ilist<0>{};
      else return ilist<>{};
    } else return ilist<0>{};
  } else return ilist<>{};
}

// A closed alternative: true in state I; `*` projects it.
template <std::size_t I, class S>
struct state_carrier {
  std::remove_reference_t<S>* s;
  bool on;
  constexpr explicit operator bool() const noexcept { return on; }
  constexpr decltype(auto) operator*() const { return project<I>(static_cast<S&&>(*s)); }
};
struct empty_carrier {
  bool on;
  constexpr explicit operator bool() const noexcept { return on; }
};
}  // namespace detail

template <class S, class Sel>
inline constexpr auto alternatives = detail::alternatives_of<S, Sel>();

template <std::size_t I, class Sel, class S>
constexpr auto alternative(S&& s) {
  using U = std::remove_cvref_t<S>;
  if constexpr (alt_kind<S> == 1) return detail::state_carrier<I, S>{std::addressof(s), detail::model_t<S>::index(s) == I};
  else if constexpr (std::is_same_v<Sel, select_empty>)
    return detail::empty_carrier{!static_cast<bool>(alternative_traits<U>::has_value(s))};
  else if constexpr (detail::selector<Sel>::kind == 0)
    return alternative_traits<U>::template try_init<typename detail::selector<Sel>::type>(std::forward<S>(s));
  else return alternative_traits<U>::template try_cast<typename detail::selector<Sel>::type>(std::forward<S>(s));
}

#endif

// ---------------------------------------------------------------------------------------------
// Decomposition patterns ([P2688R6] §6.6): the structured-binding size of a subject.

namespace detail {
template <class T>
consteval std::size_t binding_size_of() {
  using U = std::remove_cvref_t<T>;
  if constexpr (std::is_same_v<U, void_value> || std::is_void_v<U>) return npos;
  else if constexpr (std::is_array_v<U>) return std::extent_v<U>;
  else if constexpr (requires { std::tuple_size<U>::value; }) return std::tuple_size<U>::value;
  else if constexpr (!std::is_class_v<U> || std::is_union_v<U>) return npos;
#if YCXX_P2688_REFLECTION
  else {
    // [dcl.struct.bind]: every non-static data member is a direct member of U or of the same
    // base class.
    constexpr auto ctx = std::meta::access_context::unchecked();
    constexpr std::size_t own = std::meta::nonstatic_data_members_of(^^U, ctx).size();
    if constexpr (own != 0) return own;
    else {
      constexpr auto bases = std::define_static_array(std::meta::bases_of(^^U, ctx));
      if constexpr (bases.size() == 1) return binding_size_of<typename[:std::meta::type_of(bases[0]):]>();
      else if constexpr (bases.size() == 0) return 0;
      else return npos;
    }
  }
#else
  else return npos;
#endif
}
}  // namespace detail

template <class S>
inline constexpr std::size_t binding_size = detail::binding_size_of<S>();
template <class S, std::size_t N>
inline constexpr bool decomposable = binding_size<S> == N;
template <class S, std::size_t N>
inline constexpr bool decomposable_at_least = binding_size<S> != npos && binding_size<S> >= N;

// ---------------------------------------------------------------------------------------------
// Several subjects form an unnamed product whose elements keep their value categories
// ([P2688R6] §13.9). It is an aggregate, so its reference members extend the lifetime of
// temporaries, and it is tuple-like.

template <class... A>
struct product;
template <>
struct product<> {};
template <class A0>
struct product<A0> {
  A0 m0;
};
template <class A0, class A1>
struct product<A0, A1> {
  A0 m0;
  A1 m1;
};
template <class A0, class A1, class A2>
struct product<A0, A1, A2> {
  A0 m0;
  A1 m1;
  A2 m2;
};
template <class A0, class A1, class A2, class A3>
struct product<A0, A1, A2, A3> {
  A0 m0;
  A1 m1;
  A2 m2;
  A3 m3;
};
template <class A0, class A1, class A2, class A3, class A4>
struct product<A0, A1, A2, A3, A4> {
  A0 m0;
  A1 m1;
  A2 m2;
  A3 m3;
  A4 m4;
};
template <class A0, class A1, class A2, class A3, class A4, class A5>
struct product<A0, A1, A2, A3, A4, A5> {
  A0 m0;
  A1 m1;
  A2 m2;
  A3 m3;
  A4 m4;
  A5 m5;
};
template <class A0, class A1, class A2, class A3, class A4, class A5, class A6>
struct product<A0, A1, A2, A3, A4, A5, A6> {
  A0 m0;
  A1 m1;
  A2 m2;
  A3 m3;
  A4 m4;
  A5 m5;
  A6 m6;
};
template <class A0, class A1, class A2, class A3, class A4, class A5, class A6, class A7>
struct product<A0, A1, A2, A3, A4, A5, A6, A7> {
  A0 m0;
  A1 m1;
  A2 m2;
  A3 m3;
  A4 m4;
  A5 m5;
  A6 m6;
  A7 m7;
};
template <class... A>
product(A&&...) -> product<A&&...>;

template <std::size_t I, class... A>
constexpr auto&& product_member(const product<A...>& p) noexcept {
  if constexpr (I == 0) return p.m0;
  else if constexpr (I == 1) return p.m1;
  else if constexpr (I == 2) return p.m2;
  else if constexpr (I == 3) return p.m3;
  else if constexpr (I == 4) return p.m4;
  else if constexpr (I == 5) return p.m5;
  else if constexpr (I == 6) return p.m6;
  else return p.m7;
}

template <std::size_t I, class... A>
constexpr std::tuple_element_t<I, std::tuple<A...>> get(const product<A...>& p) noexcept {
  return static_cast<std::tuple_element_t<I, std::tuple<A...>>>(product_member<I>(p));
}

// ---------------------------------------------------------------------------------------------
// Exhaustiveness and usefulness ([P2688R6] §11). The lowering describes each case with a
// pattern type, and `analyze` runs a pattern-matrix usefulness check over them at compile time.

struct wild {};                // `_`
struct opaque {};              // a refutable test that covers nothing
template <class T>
struct decl {};                // a declaration pattern of declared type T
template <class F>
struct placeholder {};         // a declaration pattern with a placeholder type: F is `[](decl) {}`
template <class F>
struct value {};               // a value or predicate pattern: F returns the constant
template <class N>
struct named {};               // a bare name: N is the type of `name<...>(0)`
template <class... P>
struct decomp {};              // `[P...]`, and a structured-binding declaration pattern
struct rest {};                // `...`, or a placeholder declaration pack, in a decomposition
template <class F>
struct rest_placeholder {};    // `auto&& ...xs`: F is `[](auto&&) {}`
template <class P>
struct alt {};                 // `{ P }`
template <class T, class P>
struct alt_type {};            // `{ T: P }`
template <class C, class P>
struct alt_if {};              // `{ C: P }`: C is `[]<class X>() { return C<X>; }`
template <class F, class P>
struct alt_named {};           // `{ .name: P }`: F returns the selector's state value
template <class F>
struct alt_named_only {};      // `{ .name }`
struct alt_empty {};           // `{}`
template <class... P>
struct either {};              // `P1 or P2`
template <class P>
struct guarded {};             // a case with a guard: checked, but it covers nothing

namespace detail {

template <class S, std::size_t I>
constexpr auto elem_probe() {
  using U = std::remove_cvref_t<S>;
  if constexpr (std::is_array_v<U>) {
    return std::type_identity<decltype(p2688::forward_like<S>(std::declval<std::remove_extent_t<U>&>()))>{};
  } else if constexpr (requires { std::tuple_size<U>::value; }) {
    if constexpr (requires { std::declval<S>().template get<I>(); })
      return std::type_identity<decltype(std::declval<S>().template get<I>())>{};
    else {
      using std::get;
      return std::type_identity<decltype(get<I>(std::declval<S>()))>{};
    }
  }
#if YCXX_P2688_REFLECTION
  else if constexpr (std::is_class_v<U>) {
    constexpr auto ctx = std::meta::access_context::unchecked();
    constexpr auto members = std::define_static_array(std::meta::nonstatic_data_members_of(^^U, ctx));
    if constexpr (I < members.size()) return std::type_identity<decltype((std::declval<S>().[:members[I]:]))>{};
    else return std::type_identity<void_value>{};
  }
#endif
  else return std::type_identity<void_value>{};
}

}  // namespace detail

// The type a decomposition pattern's I-th element sees.
template <class S, std::size_t I>
using elem_t = typename decltype(detail::elem_probe<S, I>())::type;

#if YCXX_P2688_FULL
namespace check {

template <class T, std::size_t N>
struct vec {
  T items[N]{};
  std::size_t n = 0;
  constexpr bool push(const T& t) {
    if (n == N) return false;
    items[n++] = t;
    return true;
  }
  constexpr const T& operator[](std::size_t i) const { return items[i]; }
  constexpr T& operator[](std::size_t i) { return items[i]; }
  constexpr std::size_t size() const { return n; }
};

inline constexpr std::size_t max_nodes = 256;
inline constexpr std::size_t max_kids = 512;
inline constexpr std::size_t max_domains = 32;
inline constexpr std::size_t max_ctors = 32;
inline constexpr std::size_t max_rows = 48;
inline constexpr std::size_t max_cols = 10;
inline constexpr std::size_t label_size = 40;

using label = carray<char, label_size>;

constexpr label make_label(const char* s, std::size_t n) {
  label l{};
  for (std::size_t i = 0; i < n && i + 1 < label_size; ++i) l[i] = s[i];
  return l;
}
constexpr label make_label(const char* s) {
  std::size_t n = 0;
  while (s[n]) ++n;
  return make_label(s, n);
}
template <class Str>
  requires requires(const Str& t) { t.data(); t.size(); }
constexpr label make_label(const Str& s) {
  return make_label(s.data(), s.size());
}

// `assumed`: an enumeration's value without reflection to list the enumerators. It covers its
// part of the domain for exhaustiveness (nothing can be shown missing) and nothing for
// redundancy.
enum class node_kind : unsigned char { wild, none, opaque, ctor, either, assumed };
struct node {
  node_kind kind = node_kind::wild;
  std::size_t domain = 0;
  std::size_t ctor = 0;
  std::size_t first = 0;  // its children are kids[first, first + count)
  std::size_t count = 0;
};

enum class domain_kind : unsigned char { finite, product };
struct domain {
  const void* key = nullptr;
  domain_kind kind = domain_kind::finite;
  bool residual = false;
  std::size_t nctors = 0;
  std::size_t arity[max_ctors]{};
  label labels[max_ctors]{};
};

template <class T>
struct type_key {
  static constexpr char key = 0;
};

inline constexpr std::size_t wild_node = 0;
inline constexpr std::size_t none_node = 1;
inline constexpr std::size_t opaque_node = 2;
inline constexpr std::size_t assumed_node = 3;

struct graph {
  vec<node, max_nodes> nodes;
  vec<std::size_t, max_kids> kids;
  vec<domain, max_domains> domains;
  bool overflow = false;

  constexpr graph() {
    nodes.push(node{node_kind::wild});
    nodes.push(node{node_kind::none});
    nodes.push(node{node_kind::opaque});
    nodes.push(node{node_kind::assumed});
  }
  constexpr std::size_t add(node n, const std::size_t* children, std::size_t count) {
    n.first = kids.size();
    n.count = count;
    for (std::size_t i = 0; i < count; ++i) overflow = !kids.push(children[i]) || overflow;
    if (!nodes.push(n)) {
      overflow = true;
      return opaque_node;
    }
    return nodes.size() - 1;
  }
  constexpr std::size_t ctor(std::size_t d, std::size_t c, const std::size_t* children, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
      if (children[i] == none_node) return none_node;
    return add(node{node_kind::ctor, d, c}, children, count);
  }
  // `P1 or P2`, without the alternatives that match nothing.
  constexpr std::size_t either(const std::size_t* children, std::size_t count) {
    std::size_t live[max_ctors]{};
    std::size_t n = 0;
    for (std::size_t i = 0; i < count; ++i)
      if (children[i] != none_node && n < max_ctors) live[n++] = children[i];
    if (n == 0) return none_node;
    if (n == 1) return live[0];
    return add(node{node_kind::either}, live, n);
  }
};

template <class T>
consteval label type_label() {
#if YCXX_P2688_REFLECTION
  return make_label(std::meta::display_string_of(^^T));
#else
  return make_label("...");
#endif
}

template <class U>
consteval std::size_t find_domain(graph& g, domain_kind kind, std::size_t arity) {
  const void* key = &type_key<U>::key;
  for (std::size_t i = 0; i < g.domains.size(); ++i)
    if (g.domains[i].key == key && g.domains[i].kind == kind && (kind != domain_kind::product || g.domains[i].arity[0] == arity))
      return i;
  return npos;
}

template <class S>
consteval std::size_t product_domain(graph& g, std::size_t arity) {
  using U = std::remove_cvref_t<S>;
  if (std::size_t d = find_domain<U>(g, domain_kind::product, arity); d != npos) return d;
  domain d{};
  d.key = &type_key<U>::key;
  d.kind = domain_kind::product;
  d.nctors = 1;
  d.arity[0] = arity;
  if (!g.domains.push(d)) g.overflow = true;
  return g.domains.size() - 1;
}

// The finite domain of `S` (bool, an enumeration with reflection, a closed alternative type), or
// npos.
template <class S>
consteval std::size_t finite_domain(graph& g) {
  using U = std::remove_cvref_t<S>;
  if (std::size_t d = find_domain<U>(g, domain_kind::finite, 0); d != npos) return d;
  domain d{};
  d.key = &type_key<U>::key;
  if constexpr (std::is_same_v<U, bool>) {
    d.nctors = 2;
    d.labels[0] = make_label("false");
    d.labels[1] = make_label("true");
  }
#if YCXX_P2688_REFLECTION
  else if constexpr (std::is_enum_v<U>) {
    using UT = std::underlying_type_t<U>;
    UT seen[max_ctors]{};
    template for (constexpr std::meta::info e : std::define_static_array(std::meta::enumerators_of(^^U))) {
      const UT v = static_cast<UT>([:e:]);
      bool dup = false;
      for (std::size_t i = 0; i < d.nctors; ++i) dup = dup || seen[i] == v;
      if (!dup && d.nctors < max_ctors) {
        seen[d.nctors] = v;
        d.labels[d.nctors++] = make_label(std::meta::identifier_of(e));
      }
    }
    // Other values of the underlying type remain possible, unless the enumerators name both
    // values of a `bool` base ([P2688R6] §11.1).
    d.residual = !(std::is_same_v<UT, bool> && d.nctors == 2);
  }
#endif
  else if constexpr (closed_model<U>::closed) {
    using M = closed_model<U>;
    d.nctors = M::size;
    d.residual = M::residual;
    [&]<std::size_t... I>(std::index_sequence<I...>) {
      ((d.arity[I] = state_projectable<U&, I> ? 1 : 0), ...);
      ((d.labels[I] = M::kinds[I] == state_kind::projectable ? type_label<state_type<U&, I>>() : make_label("")), ...);
    }(std::make_index_sequence<M::size>{});
  } else return npos;
  if (!g.domains.push(d)) g.overflow = true;
  return g.domains.size() - 1;
}

template <class P>
struct lowering;

template <class P, class S>
consteval std::size_t lower(graph& g) {
  return lowering<P>::template run<S>(g);
}

template <>
struct lowering<wild> {
  template <class S>
  static consteval std::size_t run(graph&) {
    return std::is_same_v<std::remove_cvref_t<S>, void_value> ? wild_node : wild_node;
  }
};
template <>
struct lowering<opaque> {
  template <class S>
  static consteval std::size_t run(graph&) {
    return opaque_node;
  }
};
template <class T>
struct lowering<decl<T>> {
  template <class S>
  static consteval std::size_t run(graph&) {
    if constexpr (decl_static<T, S>) return wild_node;
    else if constexpr (decl_poly<T, S>) return opaque_node;
    else return none_node;
  }
};
template <class F>
struct lowering<placeholder<F>> {
  template <class S>
  static consteval std::size_t run(graph&) {
    return placeholder_viable<F, S> ? wild_node : none_node;
  }
};

template <class S, class F>
consteval std::size_t value_node(graph& g) {
  constexpr value_kind k = value_kind_of<S, F>();
  using U = std::remove_cvref_t<S>;
  if constexpr (k == value_kind::none) return none_node;
  else if constexpr (k == value_kind::state) {
    const std::size_t d = finite_domain<S>(g);
    constexpr unsigned long long mask = detail::advertised_mask<S, F>();
    std::size_t alts[max_ctors]{};
    std::size_t n = 0;
    for (std::size_t i = 0; i < 64 && n < max_ctors; ++i)
      if ((mask >> i) & 1) alts[n++] = g.ctor(d, i, nullptr, 0);
    return g.either(alts, n);
  } else if constexpr (k == value_kind::equal && std::is_same_v<U, bool> && std::is_same_v<std::remove_cvref_t<decltype(F{}())>, bool>) {
    return g.ctor(finite_domain<S>(g), F{}() ? 1 : 0, nullptr, 0);
  }
#if YCXX_P2688_REFLECTION
  else if constexpr (k == value_kind::equal && std::is_enum_v<U> && std::is_same_v<std::remove_cvref_t<decltype(F{}())>, U>) {
    const std::size_t d = finite_domain<S>(g);
    using UT = std::underlying_type_t<U>;
    const UT v = static_cast<UT>(F{}());
    std::size_t i = 0;
    std::size_t found = npos;
    UT seen[max_ctors]{};
    template for (constexpr std::meta::info e : std::define_static_array(std::meta::enumerators_of(^^U))) {
      const UT w = static_cast<UT>([:e:]);
      bool dup = false;
      for (std::size_t j = 0; j < i; ++j) dup = dup || seen[j] == w;
      if (!dup && i < max_ctors) {
        seen[i] = w;
        if (w == v) found = i;
        ++i;
      }
    }
    return found == npos ? opaque_node : g.ctor(d, found, nullptr, 0);
  }
#else
  else if constexpr (k == value_kind::equal && std::is_enum_v<U> && std::is_same_v<std::remove_cvref_t<decltype(F{}())>, U>) {
    return assumed_node;
  }
#endif
  else return opaque_node;
}

template <class F>
struct lowering<value<F>> {
  template <class S>
  static consteval std::size_t run(graph& g) {
    return value_node<S, F>(g);
  }
};
template <class N>
struct lowering<named<N>> {
  template <class S>
  static consteval std::size_t run(graph& g) {
    if constexpr (requires { typename N::type; }) return lower<decl<typename N::type>, S>(g);
    else return value_node<S, N>(g);
  }
};

template <class P>
inline constexpr bool is_rest = false;
template <>
inline constexpr bool is_rest<rest> = true;
template <class F>
inline constexpr bool is_rest<rest_placeholder<F>> = true;

template <class E, class F>
consteval std::size_t rest_element(graph&, rest_placeholder<F>*) {
  return placeholder_viable<F, E> ? wild_node : none_node;
}
template <class E>
consteval std::size_t rest_element(graph&, rest*) {
  return wild_node;
}

template <>
struct lowering<rest> {
  template <class S>
  static consteval std::size_t run(graph&) {
    return wild_node;
  }
};

template <class... P>
struct lowering<decomp<P...>> {
  static constexpr std::size_t n = sizeof...(P);
  static constexpr std::size_t rest_at = [] {
    constexpr bool r[] = {is_rest<P>..., false};
    for (std::size_t i = 0; i < n; ++i)
      if (r[i]) return i;
    return npos;
  }();

  template <class S>
  static consteval std::size_t run(graph& g) {
    constexpr std::size_t m = binding_size<S>;
    if constexpr (m == npos) return none_node;
    else if constexpr (rest_at == npos && m != n) return none_node;
    else if constexpr (rest_at != npos && m + 1 < n) return none_node;
    else {
      std::size_t children[m + 1]{};
      [&]<std::size_t... J>(std::index_sequence<J...>) {
        ((children[J] = element<S, J, m>(g)), ...);
      }(std::make_index_sequence<m>{});
      return g.ctor(product_domain<S>(g, m), 0, children, m);
    }
  }

  // The pattern that matches element J of an m-element subject.
  template <class S, std::size_t J, std::size_t M>
  static consteval std::size_t element(graph& g) {
    using E = elem_t<S, J>;
    if constexpr (rest_at == npos) return lower<std::tuple_element_t<J, std::tuple<P...>>, E>(g);
    else if constexpr (J < rest_at) return lower<std::tuple_element_t<J, std::tuple<P...>>, E>(g);
    else if constexpr (J < rest_at + (M + 1 - n)) {
      using R = std::tuple_element_t<rest_at, std::tuple<P...>>;
      return rest_element<E>(g, static_cast<R*>(nullptr));
    } else return lower<std::tuple_element_t<J + n - M, std::tuple<P...>>, E>(g);
  }
};

// Which states an alternative pattern considers: `Pick::template ok<S, I>()`.
struct pick_all {
  template <class S, std::size_t I>
  static consteval bool ok() {
    return true;
  }
};
template <class T>
struct pick_type {
  template <class S, std::size_t I>
  static consteval bool ok() {
    return std::is_same_v<state_type<S, I>, T>;
  }
};
// C is `[](auto t) { return Concept<typename decltype(t)::type>; }`.
template <class C>
struct pick_if {
  template <class S, std::size_t I>
  static consteval bool ok() {
    return C{}(std::type_identity<state_type<S, I>>{});
  }
};
template <class F>
struct pick_named {
  template <class S, std::size_t I>
  static consteval bool ok() {
    return named_state_of<S, F>() == I;
  }
};

template <class S, class P, class Pick, std::size_t J>
consteval std::size_t state_node(graph& g, std::size_t d) {
  if constexpr (!state_projectable<S, J>) return none_node;
  else if constexpr (!Pick::template ok<S, J>()) return none_node;
  else {
    const std::size_t sub = lower<P, projection_t<S, J>>(g);
    return sub == none_node ? none_node : g.ctor(d, J, &sub, 1);
  }
}
template <class S, class P, class Pick, std::size_t... J>
consteval std::size_t states_node_of(graph& g, std::size_t d, std::index_sequence<J...>) {
  std::size_t alts[sizeof...(J) + 1]{};
  std::size_t k = 0;
  ((alts[k++] = state_node<S, P, Pick, J>(g, d)), ...);
  return g.either(alts, k);
}

// The states of a closed `S` that `Pick` selects, each matching P.
template <class S, class P, class Pick>
consteval std::size_t states_node(graph& g) {
  using U = std::remove_cvref_t<S>;
  if constexpr (alt_kind<S> == 2) return opaque_node;
  else if constexpr (alt_kind<S> != 1) return none_node;
  else return states_node_of<S, P, Pick>(g, finite_domain<S>(g), std::make_index_sequence<closed_model<U>::size>{});
}

template <class P>
struct lowering<alt<P>> {
  template <class S>
  static consteval std::size_t run(graph& g) {
    return states_node<S, P, pick_all>(g);
  }
};
template <class T, class P>
struct lowering<alt_type<T, P>> {
  template <class S>
  static consteval std::size_t run(graph& g) {
    return states_node<S, P, pick_type<T>>(g);
  }
};
template <class C, class P>
struct lowering<alt_if<C, P>> {
  template <class S>
  static consteval std::size_t run(graph& g) {
    return states_node<S, P, pick_if<C>>(g);
  }
};
template <class F, class P>
struct lowering<alt_named<F, P>> {
  template <class S>
  static consteval std::size_t run(graph& g) {
    if constexpr (alt_kind<S> != 1) return none_node;
    else return states_node<S, P, pick_named<F>>(g);
  }
};
template <class F>
struct lowering<alt_named_only<F>> {
  template <class S>
  static consteval std::size_t run(graph& g) {
    if constexpr (alt_kind<S> != 1) return none_node;
    else {
      const std::size_t d = finite_domain<S>(g);
      const std::size_t i = named_state_of<S, F>();
      if (i >= g.domains[d].nctors) return none_node;
      std::size_t sub = wild_node;
      return g.ctor(d, i, &sub, g.domains[d].arity[i]);
    }
  }
};
template <>
struct lowering<alt_empty> {
  template <class S>
  static consteval std::size_t run(graph& g) {
    if constexpr (alt_kind<S> == 2) return open_has_value<S> ? opaque_node : none_node;
    else if constexpr (alt_kind<S> != 1) return none_node;
    else {
      const std::size_t d = finite_domain<S>(g);
      std::size_t alts[max_ctors]{};
      std::size_t k = 0;
      for (std::size_t i = 0; i < closed_model<std::remove_cvref_t<S>>::size; ++i)
        if (closed_model<std::remove_cvref_t<S>>::empties[i] && k < max_ctors) {
          std::size_t sub = wild_node;
          alts[k++] = g.ctor(d, i, &sub, g.domains[d].arity[i]);
        }
      return g.either(alts, k);
    }
  }
};
template <class... P>
struct lowering<either<P...>> {
  template <class S>
  static consteval std::size_t run(graph& g) {
    std::size_t alts[sizeof...(P) + 1]{};
    std::size_t k = 0;
    ((alts[k++] = lower<P, S>(g)), ...);
    return g.either(alts, k);
  }
};

// Pattern matrices.
struct row {
  std::size_t cols[max_cols]{};
  std::size_t n = 0;
};
struct matrix {
  row rows[max_rows]{};
  std::size_t n = 0;
  bool overflow = false;
  constexpr void push(const row& r) {
    if (n == max_rows) overflow = true;
    else rows[n++] = r;
  }
};

constexpr row tail(const row& r, const std::size_t* front, std::size_t count) {
  row out{};
  for (std::size_t i = 0; i < count && out.n < max_cols; ++i) out.cols[out.n++] = front[i];
  for (std::size_t i = 1; i < r.n && out.n < max_cols; ++i) out.cols[out.n++] = r.cols[i];
  return out;
}

// Expands or-patterns at the head and drops rows that cannot cover anything there.
constexpr matrix normalize(const graph& g, const matrix& p) {
  matrix out{};
  out.overflow = p.overflow;
  matrix work = p;
  for (std::size_t i = 0; i < work.n; ++i) {
    const row& r = work.rows[i];
    const node& h = g.nodes[r.cols[0]];
    if (h.kind == node_kind::either) {
      for (std::size_t k = 0; k < h.count; ++k) {
        row alt = r;
        alt.cols[0] = g.kids[h.first + k];
        work.push(alt);
      }
    } else if (h.kind == node_kind::wild || h.kind == node_kind::ctor) out.push(r);
  }
  if (work.overflow) out.overflow = true;
  return out;
}

constexpr matrix specialize(const graph& g, const matrix& p, std::size_t d, std::size_t c) {
  matrix out{};
  out.overflow = p.overflow;
  const std::size_t arity = g.domains[d].arity[c];
  for (std::size_t i = 0; i < p.n; ++i) {
    const row& r = p.rows[i];
    const node& h = g.nodes[r.cols[0]];
    if (h.kind == node_kind::wild) {
      std::size_t w[max_cols]{};
      out.push(tail(r, w, arity));
    } else if (h.kind == node_kind::ctor && h.domain == d && h.ctor == c) {
      out.push(tail(r, &g.kids.items[h.first], h.count));
    }
  }
  return out;
}

constexpr matrix default_matrix(const matrix& p, const graph& g) {
  matrix out{};
  out.overflow = p.overflow;
  for (std::size_t i = 0; i < p.n; ++i)
    if (g.nodes[p.rows[i].cols[0]].kind == node_kind::wild) out.push(tail(p.rows[i], nullptr, 0));
  return out;
}

// The domain of the head column, if a constructor names one, and whether every constructor of
// it appears.
constexpr std::size_t head_domain(const graph& g, const matrix& p, const row* q) {
  if (q && g.nodes[q->cols[0]].kind == node_kind::ctor) return g.nodes[q->cols[0]].domain;
  for (std::size_t i = 0; i < p.n; ++i)
    if (g.nodes[p.rows[i].cols[0]].kind == node_kind::ctor) return g.nodes[p.rows[i].cols[0]].domain;
  return npos;
}
constexpr bool complete(const graph& g, const matrix& p, std::size_t d) {
  for (std::size_t c = 0; c < g.domains[d].nctors; ++c) {
    bool seen = false;
    for (std::size_t i = 0; i < p.n && !seen; ++i) {
      const node& h = g.nodes[p.rows[i].cols[0]];
      seen = h.kind == node_kind::ctor && h.domain == d && h.ctor == c;
    }
    if (!seen) return false;
  }
  return true;
}

// Whether a value matched by `q` is matched by no row of `p`. With `residual`, the states a
// domain does not require (variant's valueless state, unnamed enumeration values) count.
constexpr bool useful(const graph& g, const matrix& p0, const row& q, bool residual, int depth = 0) {
  if (q.n == 0) return p0.n == 0;
  if (depth > 64) return true;
  const matrix p = normalize(g, p0);
  const node& h = g.nodes[q.cols[0]];
  if (h.kind == node_kind::none) return false;
  if (h.kind == node_kind::either) {
    for (std::size_t k = 0; k < h.count; ++k) {
      row alt = q;
      alt.cols[0] = g.kids[h.first + k];
      if (useful(g, p, alt, residual, depth + 1)) return true;
    }
    return false;
  }
  if (h.kind == node_kind::ctor)
    return useful(g, specialize(g, p, h.domain, h.ctor), tail(q, &g.kids.items[h.first], h.count), residual, depth + 1);
  const std::size_t d = head_domain(g, p, nullptr);
  if (d != npos && complete(g, p, d)) {
    for (std::size_t c = 0; c < g.domains[d].nctors; ++c) {
      std::size_t w[max_cols]{};
      if (useful(g, specialize(g, p, d, c), tail(q, w, g.domains[d].arity[c]), residual, depth + 1)) return true;
    }
    if (!(residual && g.domains[d].residual)) return false;
  }
  return useful(g, default_matrix(p, g), tail(q, nullptr, 0), residual, depth + 1);
}

struct witness {
  label cols[max_cols]{};
  std::size_t n = 0;
};

// A view of a label's characters.
struct chars {
  const char* p = nullptr;
  std::size_t n = 0;
  constexpr std::size_t size() const { return n; }
  constexpr const char* data() const { return p; }
  constexpr const char* begin() const { return p; }
  constexpr const char* end() const { return p + n; }
  friend constexpr bool operator==(chars a, const char* b) {
    std::size_t i = 0;
    for (; i < a.n; ++i)
      if (b[i] != a.p[i]) return false;
    return b[i] == 0;
  }
};
constexpr chars cstr(const char* s) {
  std::size_t n = 0;
  while (s[n]) ++n;
  return chars{s, n};
}
constexpr void append(label& out, std::size_t& at, chars s) {
  for (char c : s)
    if (at + 1 < label_size) out[at++] = c;
}
constexpr void append(label& out, std::size_t& at, const char* s) { append(out, at, cstr(s)); }
constexpr chars view(const label& l) {
  std::size_t n = 0;
  while (n < label_size && l[n]) ++n;
  return chars{l.data(), n};
}

// The example a missing constructor `c` of domain `d` is shown as, from its fields' examples.
constexpr label show(const graph& g, std::size_t d, std::size_t c, const label* fields) {
  label out{};
  std::size_t at = 0;
  const domain& dom = g.domains[d];
  if (dom.kind == domain_kind::product) {
    append(out, at, "[");
    for (std::size_t i = 0; i < dom.arity[0]; ++i) {
      if (i) append(out, at, ", ");
      append(out, at, view(fields[i]));
    }
    append(out, at, "]");
  } else if (dom.arity[c] == 1) {
    append(out, at, "{ ");
    append(out, at, view(fields[0]) == "_" && view(dom.labels[c]).size() ? view(dom.labels[c]) : view(fields[0]));
    append(out, at, " }");
  } else if (view(dom.labels[c]).size()) append(out, at, view(dom.labels[c]));
  else append(out, at, "{}");
  return out;
}

// An example of `n` values that no row of `p` matches (required states only).
constexpr bool missing(const graph& g, const matrix& p0, std::size_t n, witness& w, int depth = 0) {
  if (n == 0) return p0.n == 0;
  if (depth > 64) return false;
  const matrix p = normalize(g, p0);
  const std::size_t d = head_domain(g, p, nullptr);
  if (d != npos && complete(g, p, d)) {
    for (std::size_t c = 0; c < g.domains[d].nctors; ++c) {
      const std::size_t a = g.domains[d].arity[c];
      witness sub{};
      if (missing(g, specialize(g, p, d, c), a + n - 1, sub, depth + 1)) {
        w.n = 0;
        w.cols[w.n++] = show(g, d, c, sub.cols);
        for (std::size_t i = a; i < sub.n; ++i) w.cols[w.n++] = sub.cols[i];
        return true;
      }
    }
    return false;
  }
  witness sub{};
  if (!missing(g, default_matrix(p, g), n - 1, sub, depth + 1)) return false;
  w.n = 0;
  label head = make_label("_");
  if (d != npos) {
    for (std::size_t c = 0; c < g.domains[d].nctors; ++c) {
      bool seen = false;
      for (std::size_t i = 0; i < p.n && !seen; ++i) {
        const node& h = g.nodes[p.rows[i].cols[0]];
        seen = h.kind == node_kind::ctor && h.domain == d && h.ctor == c;
      }
      if (!seen) {
        label fields[max_cols]{};
        for (auto& f : fields) f = make_label("_");
        head = show(g, d, c, fields);
        break;
      }
    }
  }
  w.cols[w.n++] = head;
  for (std::size_t i = 0; i < sub.n; ++i) w.cols[w.n++] = sub.cols[i];
  return true;
}

// The verdict on a match selection, usable as a `static_assert` message.
struct result {
  bool ok = true;
  char text[160]{};
  std::size_t len = 0;
  constexpr const char* data() const { return text; }
  constexpr std::size_t size() const { return len; }
  constexpr void say(check::chars s) {
    for (char c : s)
      if (len + 1 < sizeof text) text[len++] = c;
  }
  constexpr void say(const char* s) { say(check::cstr(s)); }
  constexpr void say_number(std::size_t v) {
    char digits[24]{};
    std::size_t k = 0;
    do {
      digits[k++] = static_cast<char>('0' + v % 10);
      v /= 10;
    } while (v);
    while (k) {
      --k;
      say(check::chars{&digits[k], 1});
    }
  }
};

template <class P>
struct case_of {
  using pattern = P;
  static constexpr bool has_guard = false;
};
template <class P>
struct case_of<guarded<P>> {
  using pattern = P;
  static constexpr bool has_guard = true;
};

}  // namespace check

#else
namespace check {
struct result {
  bool ok = true;
  constexpr const char* data() const { return ""; }
  constexpr std::size_t size() const { return 0; }
};
}  // namespace check
#endif

// Checks the cases of a match selection on a subject of type `S` ([P2688R6] §11): every case
// is viable (unless `Dependent`), no case is redundant (unless `Dependent`), and every required
// state is covered.
template <class S, bool Dependent, class... Cases>
consteval check::result analyze() {
#if !YCXX_P2688_FULL
  return check::result{};
#else
  using namespace check;
  graph g;
  std::size_t roots[sizeof...(Cases) + 1]{};
  bool guards[sizeof...(Cases) + 1]{};
  std::size_t k = 0;
  ((roots[k] = lower<typename case_of<Cases>::pattern, S>(g), guards[k] = case_of<Cases>::has_guard, ++k), ...);
  result r{};
  if (g.overflow) return r;
  // Without reflection, an enumeration value covers nothing for usefulness and its own part of
  // the domain for exhaustiveness.
  graph usefulness = g;
  usefulness.nodes[assumed_node].kind = node_kind::opaque;
  graph coverage = g;
  coverage.nodes[assumed_node].kind = node_kind::wild;
  matrix covered{};
  for (std::size_t i = 0; i < k; ++i) {
    if (roots[i] == none_node) {
      if (!Dependent) {
        r.ok = false;
        r.say("case ");
        r.say_number(i + 1);
        r.say(" cannot match the subject");
        return r;
      }
      continue;
    }
    row q{};
    q.cols[0] = roots[i];
    q.n = 1;
    if (!Dependent && !useful(usefulness, covered, q, true)) {
      r.ok = false;
      r.say("case ");
      r.say_number(i + 1);
      r.say(" is redundant");
      return r;
    }
    if (!guards[i]) covered.push(q);
  }
  if (covered.overflow) return r;
  witness w{};
  if (missing(coverage, covered, 1, w)) {
    r.ok = false;
    r.say("match is not exhaustive; example of a missing case: ");
    r.say(view(w.cols[0]));
  }
  return r;
#endif
}

// The check of a match selection, as a constant that a `static_assert` names.
template <class S, bool Dependent, class... Cases>
inline constexpr bool checked = [] {
  constexpr check::result r = analyze<S, Dependent, Cases...>();
#if defined(__cpp_static_assert) && __cpp_static_assert >= 202306L
  static_assert(r.ok, r);
#else
  static_assert(r.ok, "match selection is not exhaustive, has a redundant case, or has a case that cannot match");
#endif
  return true;
}();

// Whether pattern `P` can match a subject of type `S` ([P2688R6] §13.8).
template <class S, class P>
inline constexpr bool viable = [] {
#if YCXX_P2688_FULL
  check::graph g;
  return check::lower<P, S>(g) != check::none_node;
#else
  return true;
#endif
}();

// The size of a pack expansion of constants, and of types.
template <class... F>
constexpr std::size_t count(F...) noexcept {
  return sizeof...(F);
}
template <class... T>
inline constexpr std::size_t count_types = sizeof...(T);

}  // namespace ycxx::p2688

namespace std {
#if YCXX_P2688_FULL
template <size_t... I>
struct tuple_size<ycxx::p2688::ilist<I...>> : integral_constant<size_t, sizeof...(I)> {};
template <size_t J, size_t... I>
struct tuple_element<J, ycxx::p2688::ilist<I...>> {
  using type = const integral_constant<size_t, ycxx::p2688::carray<size_t, sizeof...(I)>{I...}[J]>;
};
#endif
template <class... A>
struct tuple_size<ycxx::p2688::product<A...>> : integral_constant<size_t, sizeof...(A)> {};
template <size_t I, class... A>
struct tuple_element<I, ycxx::p2688::product<A...>> {
  using type = tuple_element_t<I, tuple<A...>>;
};
}  // namespace std

// The short name the generated code uses.
namespace ycxx_pm = ::ycxx::p2688;

#endif
