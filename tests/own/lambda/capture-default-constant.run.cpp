// CHECKS: generic-template-argument generic-array-bound generic-constexpr-init
// CHECKS: template-body-dependent template-body-generic nested-generic thread-attributes
// CHECKS: simd-chunk init-capture-shadows init-capture-with-default init-capture-mutable
// CHECKS: init-capture-in-template
#include "../coverage-checks.h"
// #2783: in a lambda with a capture-default, naming an enclosing constant to read its value is no
// odr-use, so the id-expression is still a constant ([basic.def.odr]/5,
// [expr.prim.lambda.capture]/11, [expr.const]): in a generic lambda's specializations, and in a
// function template's definition, where the constant's value is value-dependent
// ([temp.dep.constexpr]/2). The shapes of `ycxx/hosted/thread.hpp` and `ycxx/core/simd.hpp`.
template <unsigned long N> struct E {
  static constexpr unsigned long v = N;
};
template <unsigned long N, class T> struct Element {
  using type = T;
};
template <unsigned long... I> struct Seq {};

int generic_template_argument() {
  constexpr unsigned long i = 2;
  return [&](auto) { return int(E<i>::v); }(1);
}
int generic_array_bound() {
  constexpr unsigned long i = 3;
  return [=](auto) {
    static_assert(i == 3);
    int a[i];
    return int(sizeof a / sizeof a[0]);
  }(1);
}
int generic_constexpr_init() {
  constexpr int i = 4;
  return [&](auto) {
    constexpr int k = i;
    return k;
  }(1);
}
template <class... A> int template_body_dependent() {
  constexpr unsigned long i = sizeof...(A);
  return [&] { return int(E<i>::v); }();
}
template <class... A> int template_body_generic() {
  constexpr unsigned long i = sizeof...(A);
  return [&]<class U>(U) {
    using F = typename Element<i, U>::type;
    return int(F(5)) + int(i);
  }(1);
}
// Through two lambdas with capture-defaults, the inner one generic.
int nested_generic() {
  constexpr unsigned long i = 6;
  return [&] { return [&](auto) { return int(E<i>::v); }(1); }();
}
// A constant declared in a generic lambda's body, named in a nested one (thread.hpp:204).
template <class... T> bool distinct() {
  bool ok = true;
  [&]<unsigned long... I>(Seq<I...>) {
    (
        [&] {
          constexpr unsigned long i = I;
          [&]<unsigned long... J>(Seq<J...>) { ((ok = ok && (J == i || E<i>::v != E<J>::v)), ...); }(Seq<I...>{});
        }(),
        ...);
  }(Seq<0, 1, 2>{});
  return ok;
}
// Constants of a function template named in an `if constexpr` of a generic lambda (simd.hpp:907).
template <int Size, int W> int chunk() {
  constexpr int n = Size / W, rem = Size % W;
  return [&]<unsigned long... J>(Seq<J...>) {
    if constexpr (rem == 0)
      return n * 10 + int(sizeof...(J));
    else
      return n * 10 + rem + 100;
  }(Seq<0, 1>{});
}

// An init-capture named as an enclosing constant is its own variable ([expr.prim.lambda.capture]/6):
// a generic lambda's specializations read the capture, not the constant.
int init_capture_shadows() {
  constexpr int i = 2;
  return [i = 5](auto) { return i; }(1);
}
int init_capture_with_default() {
  int x = 7;
  constexpr int i = 2;
  return [&, i = x](auto) { return i; }(1);
}
int init_capture_mutable() {
  constexpr int i = 2;
  return [i = 5](auto) mutable {
    i += 1;
    return i;
  }(1);
}
template <class T> int init_capture_in_template() {
  constexpr int i = sizeof(T);
  return [i = 19](auto) { return i; }(1);
}

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  checks.fail_if("generic-template-argument", generic_template_argument() != 2);
  checks.fail_if("generic-array-bound", generic_array_bound() != 3);
  checks.fail_if("generic-constexpr-init", generic_constexpr_init() != 4);
  checks.fail_if("template-body-dependent", template_body_dependent<int, char>() != 2);
  checks.fail_if("template-body-generic", template_body_generic<int, char, long>() != 8);
  checks.fail_if("nested-generic", nested_generic() != 6);
  checks.fail_if("thread-attributes", !distinct<int, char, long>());
  checks.fail_if("simd-chunk", chunk<8, 4>() != 22 || chunk<9, 4>() != 121);
  checks.fail_if("init-capture-shadows", init_capture_shadows() != 5);
  checks.fail_if("init-capture-with-default", init_capture_with_default() != 7);
  checks.fail_if("init-capture-mutable", init_capture_mutable() != 6);
  checks.fail_if("init-capture-in-template", init_capture_in_template<int>() != 19);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
