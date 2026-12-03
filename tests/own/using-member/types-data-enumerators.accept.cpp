// A dependent member using-declarator without `typename` whose instantiation finds a type declares
// the type's name in the specialization; the template itself does not use it as a type
// ([temp.res.general]/4, /6, [namespace.udecl]/1). (#1425)
// XFAIL: clang dependent using declaration resolved to type without 'typename' (docs/compatibility.toml, member-using-dependent-type-without-typename)
struct B {
  using X = int;
  int u = 1;
};
template <class T> struct C : T {
  using T::X;
  using T::u;
};
C<B> c;
C<B>::X x = c.u;
