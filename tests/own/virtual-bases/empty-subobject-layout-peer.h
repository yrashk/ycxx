// Classes whose virtual bases have empty subobjects, as members and bases (#2542). The test and
// its Clang or GCC peer each measure them with `LAYOUT`.
struct E {};
struct F {};
struct A : E {};
struct V : virtual A { int v; };   // an empty virtual base with an empty base
struct V3 : virtual E { int v; };  // an empty class as the virtual base
struct B2 : E { int b; };
struct V2 : virtual B2 { int v; };  // a non-empty virtual base with an empty base
struct W : virtual V { int w; };    // nested: V's virtual A reached through W
struct In { V v; };
struct P { virtual ~P() {} };
struct VP : virtual A, P { int v; };  // polymorphic, with a vptr of its own
struct X : W { char x; };             // W as a nonvirtual base: its virtual V and A move
union Un {
  V v;
  E e;
  Un() : e() {}
  ~Un() {}
};
// Members.
struct S1 { V v; [[no_unique_address]] E e; };
struct S2 { [[no_unique_address]] E e; V v; };
struct S3 { V3 v; [[no_unique_address]] E e; };
struct S4 { V2 v; [[no_unique_address]] E e; };
struct S5 { W w; [[no_unique_address]] E e; };
struct S6 { In i; [[no_unique_address]] E e; };
struct S7 { V v[2]; [[no_unique_address]] E e; };
struct S8 { VP v; [[no_unique_address]] E e; };
struct S9 { V v; [[no_unique_address]] F f; };  // a different empty type may share
struct S10 { Un u; [[no_unique_address]] E e; };
struct S11 { X x; [[no_unique_address]] E e; };
// [[no_unique_address]] members of classes with virtual bases.
struct N1 { [[no_unique_address]] V v; char c; };
struct N2 { [[no_unique_address]] V v; [[no_unique_address]] E e; };
struct N3 { [[no_unique_address]] E e; [[no_unique_address]] V v; };
struct N4 { [[no_unique_address]] W w; char c; };
struct N5 { [[no_unique_address]] V v[2]; char c; };  // an array is never potentially overlapping
struct N6 { [[no_unique_address]] X x; char c; };
struct N7 { [[no_unique_address]] V v; [[no_unique_address]] V w; };
struct N8 { char c; [[no_unique_address]] W w; [[no_unique_address]] E e; };
// Bases.
struct U1 : E { V v; };
struct U2 : V { [[no_unique_address]] E e; };
struct U3 : E, V {};
struct U4 : V { E e; };
struct U5 : E { W w; };
struct U6 : E { V2 v; };
struct U7 : V { [[no_unique_address]] V other; };

#define AT(obj, sub) int(reinterpret_cast<const char*>(sub) - reinterpret_cast<const char*>(&(obj)))
#define TO_E(p) static_cast<const E*>(p)
// Writes each size and offset to `out`; returns how many.
#define LAYOUT(name)                                                                              \
  int name(int* out) {                                                                            \
    S1 s1; S2 s2; S3 s3; S4 s4; S5 s5; S6 s6; S7 s7; S8 s8; S9 s9; S10 s10; S11 s11;             \
    N1 n1; N2 n2; N3 n3; N4 n4; N5 n5; N6 n6; N7 n7; N8 n8;                                       \
    U1 u1; U2 u2; U3 u3; U4 u4; U5 u5; U6 u6; U7 u7;                                              \
    const int values[] = {                                                                        \
        int(sizeof s1), AT(s1, &s1.e), AT(s1, TO_E(&s1.v)),                                       \
        int(sizeof s2), AT(s2, &s2.e), AT(s2, TO_E(&s2.v)),                                       \
        int(sizeof s3), AT(s3, &s3.e), AT(s3, TO_E(&s3.v)),                                       \
        int(sizeof s4), AT(s4, &s4.e), AT(s4, TO_E(&s4.v)),                                       \
        int(sizeof s5), AT(s5, &s5.e), AT(s5, TO_E(&s5.w)),                                       \
        int(sizeof s6), AT(s6, &s6.e), AT(s6, TO_E(&s6.i.v)),                                     \
        int(sizeof s7), AT(s7, &s7.e), AT(s7, TO_E(&s7.v[0])), AT(s7, TO_E(&s7.v[1])),            \
        int(sizeof s8), AT(s8, &s8.e), AT(s8, TO_E(&s8.v)),                                       \
        int(sizeof s9), AT(s9, &s9.f), AT(s9, TO_E(&s9.v)),                                       \
        int(sizeof s10), AT(s10, &s10.e),                                                         \
        int(sizeof s11), AT(s11, &s11.e), AT(s11, TO_E(&s11.x)),                                  \
        int(sizeof n1), AT(n1, &n1.c), AT(n1, TO_E(&n1.v)),                                       \
        int(sizeof n2), AT(n2, &n2.e), AT(n2, TO_E(&n2.v)),                                       \
        int(sizeof n3), AT(n3, &n3.e), AT(n3, TO_E(&n3.v)),                                       \
        int(sizeof n4), AT(n4, &n4.c), AT(n4, TO_E(&n4.w)),                                       \
        int(sizeof n5), AT(n5, &n5.c),                                                            \
        int(sizeof n6), AT(n6, &n6.c), AT(n6, static_cast<const V*>(&n6.x)),                      \
        int(sizeof n7), AT(n7, &n7.w), AT(n7, TO_E(&n7.v)), AT(n7, TO_E(&n7.w)),                  \
        int(sizeof n8), AT(n8, &n8.w), AT(n8, &n8.e), AT(n8, TO_E(&n8.w)),                        \
        int(sizeof u1), AT(u1, TO_E(&u1)), AT(u1, TO_E(&u1.v)),                                   \
        int(sizeof u2), AT(u2, &u2.e), AT(u2, TO_E(static_cast<const V*>(&u2))),                  \
        int(sizeof u3), AT(u3, TO_E(static_cast<const V*>(&u3))),                                 \
        int(sizeof u4), AT(u4, &u4.e), AT(u4, TO_E(static_cast<const V*>(&u4))),                  \
        int(sizeof u5), AT(u5, TO_E(&u5)), AT(u5, TO_E(&u5.w)),                                   \
        int(sizeof u6), AT(u6, TO_E(&u6)), AT(u6, TO_E(&u6.v)),                                   \
        int(sizeof u7), AT(u7, &u7.other), AT(u7, TO_E(static_cast<const V*>(&u7))),              \
        AT(u7, TO_E(&u7.other)),                                                                  \
    };                                                                                            \
    int n = 0;                                                                                    \
    for (int value : values) out[n++] = value;                                                    \
    return n;                                                                                     \
  }

int peer_layout(int* out);
