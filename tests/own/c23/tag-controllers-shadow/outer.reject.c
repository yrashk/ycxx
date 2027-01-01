// N3096 6.7.2.3. The explicit forward hides the outer tag.
struct s2;
typedef struct s2 Outer;
int bad(void) {
    struct s2;
    struct s1 { struct s2 *s2p; };
    return _Generic(((struct s1 *)0)->s2p, Outer *: 1);
}
//! error[ycxx]@7:21
//! error[gcc]@7:21
//! error[clang]@7:21
