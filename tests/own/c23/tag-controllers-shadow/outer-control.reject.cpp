// [basic.scope]. The forward introduces a separate type.
struct s2;
typedef struct s2 Outer;
void bad() {
    struct s2;
    struct s1 { struct s2 *s2p; };
    static_assert(__is_same(decltype(s1::s2p), Outer *)); //! error
}
