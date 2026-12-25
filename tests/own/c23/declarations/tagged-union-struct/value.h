struct Expr;
struct Pair {
    struct Expr *left;
    struct Expr *right;
};
union Value {
    unsigned long scalar;
    struct Pair pair;
    const struct Pair frozen;
};
