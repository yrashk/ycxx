// [expr.eq]. There is no composite pointer type for the two unrelated classes.
struct Node { struct Node *next; };
struct Other { struct Other *next; };
int check(void) {
    struct Node a;
    struct Other b;
    a.next = &a;
    return a.next == &b; //! error
}
