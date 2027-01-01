// [basic.scope]. A prior local declaration determines the target of the field.
// EXIT: 0
struct s2;
typedef struct s2 Outer;
int main(void) {
    struct s2;
    struct s1 { struct s2 *s2p; };
    struct s2 { struct s1 *s1p; };
    static_assert(__is_same(decltype(s1::s2p), s2 *));
    static_assert(!__is_same(Outer, s2));
    return 0;
}
