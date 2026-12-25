// N3096 6.5.16.1 and 6.7.10. Initialization cannot drop pointee const.
struct Node { const struct Node *next; };
int check(const struct Node *root) {
    struct Node *p = root->next;
    return p == 0;
}
//! error[ycxx]@4:22
//! error[gcc]@4:22
//! error[clang]@4:18
