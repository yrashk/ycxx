// #218, [meta.unary.prop] is_empty, [intro.object]/9, Itanium §1.1 (empty data member): a
// potentially-overlapping member of empty class type has zero size, so it leaves its class empty,
// even when two such members, or one and a base, of one type need distinct addresses and so make
// the class two bytes. An array, an ordinary member, a nonempty member's class, a virtual function
// or base in the member's class, or a nonzero unnamed bit-field makes the class nonempty.
struct E {};
struct F {};
struct A { [[no_unique_address]] E e; };
struct B { [[no_unique_address]] E e; [[no_unique_address]] E f; };
struct C : E { [[no_unique_address]] E e; };
struct D { [[no_unique_address]] A a; };
struct G { [[no_unique_address]] E e; int x; };
struct H { [[no_unique_address]] E e[2]; };
struct I { E e; };
struct J { [[no_unique_address]] G g; };
struct K : A { [[no_unique_address]] F f; };
struct V { virtual void f() {} };
struct L { [[no_unique_address]] V v; };
struct VB : virtual E {};
struct M { [[no_unique_address]] VB v; };
struct N { [[no_unique_address]] E e; int : 0; };
struct O { [[no_unique_address]] E e; int : 3; };
template <class T> struct P { [[no_unique_address]] T t; };
template <class Outer, class Inner> struct Adaptor : Outer { [[no_unique_address]] Inner inner; };

static_assert(__is_empty(A));
static_assert(__is_empty(B));
static_assert(__is_empty(C));
static_assert(__is_empty(D));
static_assert(!__is_empty(G));
static_assert(!__is_empty(H));
static_assert(!__is_empty(I));
static_assert(!__is_empty(J));
static_assert(__is_empty(K));
static_assert(!__is_empty(L));
static_assert(!__is_empty(VB));
static_assert(!__is_empty(M));
static_assert(__is_empty(N));
static_assert(!__is_empty(O));
static_assert(__is_empty(P<E>));
static_assert(!__is_empty(P<int>));
static_assert(!__is_empty(P<G>));
static_assert(__is_empty(Adaptor<E, F>));
static_assert(__is_empty(Adaptor<E, E>));
static_assert(!__is_empty(Adaptor<E, G>));

template <class T> constexpr bool empty = __is_empty(T);
static_assert(empty<Adaptor<A, P<E>>>);

int main() {
  if (sizeof(A) != 1 || sizeof(D) != 1 || sizeof(K) != 1) return 1;
  if (sizeof(B) != 2 || sizeof(C) != 2 || sizeof(Adaptor<E, E>) != 2) return 2;
  return 0;
}
