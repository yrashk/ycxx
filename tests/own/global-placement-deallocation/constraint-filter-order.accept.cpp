// [expr.new]/30: a placement deallocator with mismatched parameter types is
// discarded before checking its associated constraints.
// XFAIL: gcc GCC deduces against the function type and finds the Tag& match.
// XFAIL: clang Clang deduces against the function type and finds the Tag& match.
using Size = decltype(sizeof(0));
struct Tag { int n; };
struct Throws { Throws(); };
void* operator new(Size, Tag&);

template<class T> struct Checks {
  static_assert(sizeof(T) == 0, "placement cleanup constraint instantiated");
  static constexpr bool satisfied = true;
};

template<class T> requires Checks<T>::satisfied
void operator delete(void*, T);

Throws* create(Tag& tag) { return new (tag) Throws; }
