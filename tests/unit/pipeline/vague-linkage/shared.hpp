// Entities with vague linkage, which main.cpp and peer.cpp both define ([basic.def.odr]/15,
// Itanium C++ ABI §5.2): one entity, one address and one initialization in the program, whichever
// unit's definition the linker keeps (#1928, #2051, #422).
int bump();  // main.cpp counts the calls

// A class without a key function: its table and members are in every unit that uses it.
struct Keyless {
  virtual int value() const { return 7; }
};
// A class-type constant defined outside its class, as <compare>'s comparison categories are.
struct Ordering {
  int v;
  static const Ordering less;
};
inline constexpr Ordering Ordering::less{-1};
inline constexpr Ordering global_less{-2};
inline int shared_counter = 0;
// A static local initialized by a call, once in the program, and a constant-initialized one.
inline int& counted() {
  static int n = bump();
  return n;
}
inline int* plain() {
  static int k = 5;
  return &k;
}
// A closure in an inline function, passed to a template, as libycxx's __throw_bad_alloc does.
template <class F> int call(F f) { return f(); }
inline int closure() { return call([] { return 4; }); }
template <class T> T twice(T x) { return x + x; }
template <class T> inline T zero{};
template <class T> struct Box {
  static int count;
  static inline T made{};
};
template <class T> int Box<T>::count = 3;
constexpr int squared(int n) { return n * n; }  // implicitly inline

struct Addresses {
  const void* object[9];
  int (*function[2])(int);
  int& (*counted)();
  int (*closure)();
  int value;
};
// Each unit's own view: internal, so each unit compiles it against its own definitions.
static Addresses collect() {
  Keyless k;
  return {{*reinterpret_cast<const void* const*>(&k), &Ordering::less, &global_less, &shared_counter, &counted(),
           plain(), &zero<int>, &Box<long>::count, &Box<long>::made},
          {&twice<int>, &squared},
          &counted,
          &closure,
          closure() + k.value() + Box<long>::count + twice(1) + squared(3) + Ordering::less.v + global_less.v};
}
