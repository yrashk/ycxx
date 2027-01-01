// N3096 6.7.2.3 example 4. The field binds at the declaration of s1.
// EXIT: 0
struct s2;
typedef struct s2 Outer;
int main(void) {
    struct s1 { struct s2 *s2p; };
    struct s2 { struct s1 *s1p; };
    static_assert(_Generic(((struct s1 *)0)->s2p, Outer *: 1, struct s2 *: 0));
    return 0;
}
