struct Expr;
struct Pair {
    struct Expr *left;
    struct Expr *right;
};
union Value {
    int number;
    struct Pair pair;
};
struct Expr {
    int kind;
    union Value value;
    int flags;
};
