// [dcl.align], [temp.inst]/3: the class-head alignment of a member class of a class template is
// evaluated when the member class is instantiated (#303). This is libycxx's __sp_array_block
// (`shared_ptr.hpp`), the first error of <memory>, <deque> and <stack>.
struct alignas(16) Sixteen { char c; };
struct Block {
  void* p;
  long n;
};
template <class E> struct ArrayBlock : Block {
  using S = E;
  struct alignas(alignof(E) > alignof(Block) ? alignof(E) : alignof(Block)) Unit {
    unsigned char bytes[alignof(E) > alignof(Block) ? alignof(E) : alignof(Block)];
  };
  Unit units[2];
};
static_assert(alignof(ArrayBlock<char>::Unit) == 8 && sizeof(ArrayBlock<char>::Unit) == 8);
static_assert(alignof(ArrayBlock<Sixteen>::Unit) == 16 && sizeof(ArrayBlock<Sixteen>::Unit) == 16);
static_assert(sizeof(ArrayBlock<char>) == 32 && sizeof(ArrayBlock<Sixteen>) == 48);
static_assert(alignof(ArrayBlock<Sixteen>) == 16);

// A type operand, a non-dependent operand and a class with members.
template <class T> struct Outer {
  struct alignas(T) ByType { char c; };
  struct alignas(8) Fixed { char c; };
  struct alignas(T) Members {
    char c;
    int i;
    int get() const { return i; }
    static constexpr int k = sizeof(T);
  };
  char lead;
  ByType by_type;
};
static_assert(alignof(Outer<long>::ByType) == 8 && sizeof(Outer<long>::ByType) == 8);
static_assert(alignof(Outer<short>::ByType) == 2 && sizeof(Outer<short>) == 4);
static_assert(sizeof(Outer<long>) == 16 && __builtin_offsetof(Outer<long>, by_type) == 8);
static_assert(alignof(Outer<char>::Fixed) == 8 && sizeof(Outer<char>::Fixed) == 8);
static_assert(alignof(Outer<double>::Members) == 8 && sizeof(Outer<double>::Members) == 8);
static_assert(alignof(Outer<Sixteen>::Members) == 16 && Outer<Sixteen>::Members::k == 16);

// A value parameter, and a member class of a member class.
template <unsigned N> struct Value {
  struct alignas(N) Inner { char c; };
  struct Middle {
    struct alignas(N * 2) Deep { char c; };
  };
};
static_assert(alignof(Value<4>::Inner) == 4 && sizeof(Value<4>::Inner) == 4);
static_assert(alignof(Value<8>::Middle::Deep) == 16);

// A partial specialization's member class.
template <class T> struct Part;
template <class T> struct Part<T*> {
  struct alignas(T) Unit { char c; };
};
static_assert(alignof(Part<int*>::Unit) == 4 && sizeof(Part<int*>::Unit) == 4);

// Used before the enclosing class is complete, and through an alias.
template <class T> struct Early {
  struct alignas(T) U { char c; };
  using V = U;
  static constexpr unsigned long size = sizeof(V);
};
static_assert(Early<int>::size == 4);

// A local class in a member function, a member class's member class with declarators, a member
// class named through a dependent base, and a class template whose own head is aligned too.
template <class T> struct Host {
  constexpr int f() const {
    struct alignas(T) L { char c; };
    return alignof(L) * 100 + sizeof(L);
  }
  struct M {
    struct alignas(T) N { char c; } n;
    char tail;
  };
};
static_assert(Host<int>().f() == 404 && Host<double>().f() == 808);
static_assert(sizeof(Host<int>::M) == 8 && alignof(Host<int>::M::N) == 4 && sizeof(Host<char>::M) == 2);
template <class T> struct Base { struct alignas(T) U { char c; }; };
template <class T> struct Derived : Base<T> { typename Base<T>::U u; char t; };
static_assert(sizeof(Derived<long>) == 16);
template <class T> struct alignas(T) Both { struct alignas(T) In { char c; }; In in; char d; };
static_assert(sizeof(Both<int>) == 8 && alignof(Both<short>::In) == 2);
