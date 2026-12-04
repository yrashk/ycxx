// [expr.dynamic.cast], [temp.dep.expr]/3, [temp.res.general]/6: a dynamic_cast with a dependent
// operand or target type is checked when its template is instantiated, so a template that is never
// instantiated compiles (libycxx's dynamic_pointer_cast, `shared_ptr.hpp`). Its type is the
// target type.
struct B { virtual ~B(); };
struct D : B {};

template <class T, class U> T* pointer(U* u) { return dynamic_cast<T*>(u); }
template <class T, class U> constexpr T* in_condition(U* u) {
  if (auto* p = dynamic_cast<T*>(u)) return p;
  return nullptr;
}
template <class T, class U> T& lvalue(U& u) { return dynamic_cast<T&>(u); }
template <class T, class U> T&& xvalue(U&& u) { return dynamic_cast<T&&>(u); }
template <class U> const void* most_derived(const U* u) { return dynamic_cast<const void*>(u); }
template <class T> D* dependent_operand(T* t) { return dynamic_cast<D*>(t); }
template <class T> T* dependent_target(B* b) { return dynamic_cast<T*>(b); }

// The type of the expression is known where only the operand is dependent.
template <class T> auto check(T* t) {
  static_assert(__is_same(decltype(dynamic_cast<D*>(t)), D*));
  static_assert(__is_same(decltype(dynamic_cast<D&>(*t)), D&));
  static_assert(__is_same(decltype(dynamic_cast<D&&>(*t)), D&&));
  return dynamic_cast<D*>(t);
}

// Instantiations that need no run-time check: the identity and an upcast of a pointer
// ([expr.dynamic.cast]/3, /5). Reference casts are #294's.
B* up(D* d) { return pointer<B>(d) == in_condition<B>(d) ? pointer<D>(d) : nullptr; }
