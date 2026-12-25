// WG14 N3096 6.5.2.3, 6.8.4.2. Read only the member selected by the tag.
#include "config.h"

enum Op { literal, add, subtract, invalid };
struct Expr;
struct Pair {
    struct Expr *left;
    struct Expr *right;
};
union Value {
    int number;
    struct Pair operands;
};
struct Expr {
    enum Op op;
    union Value value;
};

static int evaluate(struct Expr *expr, int *result) {
    switch (expr->op) {
    case literal:
        *result = expr->value.number;
        return 1;
    case add:
    case subtract: {
        int left, right;
        if (!evaluate(expr->value.operands.left, &left) ||
            !evaluate(expr->value.operands.right, &right))
            return 0;
        *result = expr->op == add ? left + right : left - right;
        return 1;
    }
    default:
        return 0;
    }
}

int main(void) {
    struct Expr x = {literal, {5}};
    struct Expr y = {literal, {-2}};
    struct Expr sum, root;
    sum.op = add;
    sum.value.operands.left = &x;
    sum.value.operands.right = &y;
    root.op = subtract;
    root.value.operands.left = &sum;
    root.value.operands.right = &x;
    int result = 0;
    if (!evaluate(&root, &result) || result != -2)
        return 101;
    y.op = invalid;
    if (evaluate(&root, &result) || result != -2)
        return 102;
    sum.op = literal;
    sum.value.number = 5;
    if (!evaluate(&root, &result) || result != 0)
        return 103;
    return BONUS;
}
