// #310 [class.derived.general]/1, [class.mi]: `virtual` comes before or after the access-specifier;
// a class with a virtual base is neither an aggregate ([dcl.init.aggr]/1) nor standard-layout
// ([class.prop]/3), and its copy constructor is not trivial ([class.copy.ctor]/11).
struct A { int a; };
struct V1 : virtual A {};
struct V2 : public virtual A {};
struct V3 : virtual public A {};
struct V4 : virtual protected A {};
class V5 : virtual A {};
struct V6 : [[]] virtual A {};
struct W : V1 {};
static_assert(__builtin_is_virtual_base_of(A, V1) && __builtin_is_virtual_base_of(A, V2) &&
              __builtin_is_virtual_base_of(A, V3) && __builtin_is_virtual_base_of(A, V4) &&
              __builtin_is_virtual_base_of(A, V5) && __builtin_is_virtual_base_of(A, V6) &&
              __builtin_is_virtual_base_of(A, W) && !__builtin_is_virtual_base_of(V1, W));
static_assert(!__is_aggregate(V1) && !__is_aggregate(W) && !__is_standard_layout(V1) && !__is_standard_layout(W));
static_assert(!__is_trivially_copyable(V1) && !__is_trivial(V1) && !__is_trivially_copyable(W));
static_assert(!__is_polymorphic(V1) && !__is_empty(V1) && __is_base_of(A, W));
static_assert(!__is_pointer_interconvertible_base_of(A, V1));
// A class template's bases: virtual, dependent and several.
template <class T> struct Ios { T state; };
template <class T> struct Is : virtual public Ios<T> {};
template <class T> struct Os : virtual Ios<T> {};
template <class T> struct IOs : public Is<T>, public Os<T> {};
template <class T> struct Of : virtual T {};
static_assert(__builtin_is_virtual_base_of(Ios<int>, IOs<int>) && __builtin_is_virtual_base_of(A, Of<A>));
static_assert(__is_base_of(Is<int>, IOs<int>) && __is_base_of(Os<int>, IOs<int>) && !__is_aggregate(IOs<int>));
