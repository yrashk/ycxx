// [expr.assign]. The slot is not a modifiable lvalue.
struct Node;
int bad(struct Node *const *link, struct Node *item) {
    *link = item; //! error
    return 0;
}
