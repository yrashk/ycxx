// N3096 6.7.2.3 example 4 and 6.5.1.1. Neither null pointer is evaluated.
struct s1 { struct s2 *s2p; };
struct s2 { struct s1 *s1p; };
static_assert(_Generic(((struct s1 *)0)->s2p, struct s2 *: 1, default: 0));
static_assert(_Generic(((struct s2 *)0)->s1p, struct s1 *: 1, default: 0));
