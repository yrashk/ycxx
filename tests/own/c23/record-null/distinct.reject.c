// N3220 6.5.10p2. Pointers to distinct record types do not satisfy the equality constraints.
typedef struct First Input;
typedef struct Second Output;
int same(Input *lhs, Output *rhs) {
    return lhs == rhs; //! error
}
